# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

import re
import warnings
from contextlib import suppress
from copy import copy, deepcopy
from pathlib import Path
from typing import TypeAlias

import numpy as np
import pytest

from power_grid_model import (
    AngleMeasurementType,
    AttributeType as AT,
    BatchInitialization,
    BranchSide,
    CalculationInitialization,
    CalculationMethod,
    CalculationType,
    ComponentAttributeFilterOptions,
    ComponentType as CT,
    DatasetType as DT,
    ExperimentalFeatures,
    LoadGenType,
    Logger,
    LoggerType,
    MeasuredTerminalType,
    ModelStateBusKind,
    PowerGridModel,
    StateOutputRequest,
    initialize_array,
    power_grid_meta_data,
)
from power_grid_model._core import model_state as model_state_module, power_grid_model as power_grid_model_module
from power_grid_model._core.power_grid_model import _EXCLUDED_OUTPUT_COMPONENTS
from power_grid_model._core.utils import compatibility_convert_row_columnar_dataset
from power_grid_model.data_types import BatchDataset
from power_grid_model.errors import InvalidCalculationMethod, IterationDiverge, PowerGridBatchError, PowerGridError
from power_grid_model.utils import get_dataset_scenario, json_deserialize_from_file
from power_grid_model.validation import assert_valid_input_data, validate_batch_data, validate_input_data

from .utils import compare_result

"""
Testing network

source_1(1.0 p.u., 100.0 V) --internal_impedance(j10.0 ohm, sk=1000.0 VA, rx_ratio=0.0)--
-- node_0 (100.0 V) --load_2(const_i, -j5.0A, 0.0 W, 500.0 var)

u0 = 100.0 V - (j10.0 ohm * -j5.0 A) = 50.0 V

update_0:
    u_ref = 0.5 p.u. (50.0 V)
    q_specified = 100 var (-j1.0A)
u0 = 50.0 V - (j10.0 ohm * -j1.0 A) = 40.0 V

update_1:
    q_specified = 300 var (-j3.0A)
u0 = 100.0 V - (j10.0 ohm * -j3.0 A) = 70.0 V
"""


@pytest.fixture
def input_row():
    node = initialize_array(DT.input, CT.node, 1)
    node[AT.id] = 0
    node[AT.u_rated] = 100.0

    source = initialize_array(DT.input, CT.source, 1)
    source[AT.id] = 1
    source[AT.node] = 0
    source[AT.status] = 1
    source[AT.u_ref] = 1.0
    source[AT.sk] = 1000.0
    source[AT.rx_ratio] = 0.0

    sym_load = initialize_array(DT.input, CT.sym_load, 1)
    sym_load[AT.id] = 2
    sym_load[AT.node] = 0
    sym_load[AT.status] = 1
    sym_load[AT.type] = 2
    sym_load[AT.p_specified] = 0.0
    sym_load[AT.q_specified] = 500.0

    return {
        CT.node: node,
        CT.source: source,
        CT.sym_load: sym_load,
    }


@pytest.fixture
def input_col(input_row):
    return compatibility_convert_row_columnar_dataset(input_row, ComponentAttributeFilterOptions.relevant, DT.input)


@pytest.fixture(params=["input_row", "input_col"])
def input(request):
    return request.getfixturevalue(request.param)


@pytest.fixture
def sym_output():
    node = initialize_array(DT.sym_output, CT.node, 1)
    node[AT.id] = 0
    node[AT.u] = 50.0
    node[AT.u_pu] = 0.5
    node[AT.u_angle] = 0.0

    return {CT.node: node}


@pytest.fixture
def update_batch_row():
    source = initialize_array(DT.update, CT.source, 1)
    source[AT.id] = 1
    source[AT.u_ref] = 0.5

    sym_load = initialize_array(DT.update, CT.sym_load, 2)
    sym_load[AT.id] = [2, 2]
    sym_load[AT.q_specified] = [100.0, 300.0]

    return {
        CT.source: {
            "data": source,
            "indptr": np.array([0, 1, 1]),
        },
        CT.sym_load: {
            "data": sym_load,
            "indptr": np.array([0, 1, 2]),
        },
    }


@pytest.fixture
def update_batch_col(update_batch_row):
    return compatibility_convert_row_columnar_dataset(
        update_batch_row, ComponentAttributeFilterOptions.relevant, DT.update
    )


@pytest.fixture(params=["update_batch_row", "update_batch_col"])
def update_batch(request):
    return request.getfixturevalue(request.param)


@pytest.fixture
def sym_output_batch():
    node = initialize_array(DT.sym_output, CT.node, (2, 1))
    node[AT.id] = [[0], [0]]
    node[AT.u] = [[40.0], [70.0]]
    node[AT.u_pu] = [[0.4], [0.7]]
    node[AT.u_angle] = [[0.0], [0.0]]

    return {
        CT.node: node,
    }


@pytest.fixture
def model(input):
    return PowerGridModel(input)


@pytest.fixture
def empty_model():
    return PowerGridModel({})


def test_deprecated_dataset_components():
    with pytest.warns(DeprecationWarning, match="v2") as record:
        initialize_array(DT.sym_output, CT.fault, 1)
    assert [w.filename for w in record] == [__file__]
    with pytest.warns(DeprecationWarning, match="v2") as record:
        power_grid_meta_data[DT.sc_output]["sym_voltage_sensor"]
    assert [w.filename for w in record] == [__file__]
    with pytest.warns(DeprecationWarning, match="v2"):
        power_grid_meta_data[DT.sc_output].get(CT.asym_power_sensor)
    for component in [CT.transformer_tap_regulator, CT.voltage_regulator]:
        with pytest.warns(DeprecationWarning, match="v2"):
            power_grid_meta_data[DT.sc_output][component]

    with warnings.catch_warnings():
        warnings.simplefilter("error")
        initialize_array(DT.sc_output, CT.fault, 1)
        initialize_array(DT.sym_output, CT.sym_voltage_sensor, 1)
        list(power_grid_meta_data[DT.sc_output].items())
        assert CT.fault in power_grid_meta_data[DT.sym_output]
        assert power_grid_meta_data[DT.sym_output].get("unknown") is None


@pytest.mark.parametrize(
    ("calculation_type", "component"),
    [
        (calculation_type, component)
        for calculation_type, components in _EXCLUDED_OUTPUT_COMPONENTS.items()
        for component in sorted(components)
    ],
)
def test_deprecated_requested_output(model: PowerGridModel, calculation_type: CalculationType, component: CT):
    name = f"calculate_{calculation_type.name}"
    # the calculation itself may still fail afterwards, e.g. unobservable state estimation
    with pytest.warns(DeprecationWarning, match="v2") as record, suppress(KeyError, PowerGridError):
        getattr(model, name)(output_component_types={component: None})
    assert record[0].filename == __file__

    with pytest.raises(KeyError, match="v2"):
        getattr(model, f"_{name}")(output_component_types=[component], experimental_features="enabled")


def test_simple_power_flow(model: PowerGridModel, sym_output):
    result = model.calculate_power_flow()
    compare_result(result, sym_output, rtol=0.0, atol=1e-8)


@pytest.mark.parametrize(
    "calculation_initialization", [CalculationInitialization.flat, "flat", "linear", "default", "average_source"]
)
def test_simple_calculation_initialization(model: PowerGridModel, sym_output, calculation_initialization):
    result = model.calculate_power_flow(calculation_initialization=calculation_initialization)
    compare_result(result, sym_output, rtol=0.0, atol=1e-8)


def test_power_flow_model_state(model: PowerGridModel):
    output_data, model_state = model.calculate_power_flow(get_model_state=True)

    assert CT.node in output_data
    assert model_state is not None
    assert model_state.y_bus_requested
    assert model_state.jacobian_requested
    assert model_state.nodal_state_requested
    assert model_state.input_node_id.tolist() == [0]
    assert len(model_state.groups) == 1
    group = model_state.groups[0]
    assert group.y_bus is not None
    assert group.jacobians
    assert [jacobian.iteration for jacobian in group.jacobians] == list(range(1, len(group.jacobians) + 1))
    assert group.jacobian_structure is not None
    assert group.jacobian_structure.row_indptr_lu.shape == (group.mapping.n_bus + 1,)
    assert len(group.nodal_states) == len(group.jacobians)
    assert [state.iteration for state in group.nodal_states] == [jac.iteration for jac in group.jacobians]
    assert group.mapping.bus_user_id.tolist() == [0]
    assert group.y_bus.row_indptr.shape == (group.mapping.n_bus + 1,)
    assert group.y_bus.admittance_real.size > 0
    assert group.jacobians[-1].h.size == group.jacobians[-1].n.size
    assert group.jacobians[-1].l.size == group.jacobians[-1].h.size
    n_voltage_values = group.mapping.n_bus * (1 if group.mapping.is_symmetric else 3)
    assert group.nodal_states[-1].voltage_magnitude.size == n_voltage_values
    assert group.nodal_states[-1].voltage_angle.size == n_voltage_values

    admittance_real = np.asarray(group.y_bus.admittance_real)
    assert admittance_real.flags.owndata
    del group
    del model_state
    assert np.isfinite(admittance_real).all()


def test_linear_power_flow_model_state_has_no_jacobian(model: PowerGridModel):
    _, model_state = model.calculate_power_flow(
        calculation_method=CalculationMethod.linear,
        get_model_state=[StateOutputRequest(y_bus=True, jacobian=True)],
    )

    assert model_state is not None
    assert model_state.groups[0].y_bus is not None
    assert model_state.groups[0].jacobians == ()
    assert model_state.groups[0].nodal_states == ()
    assert model_state.groups[0].jacobian_structure is None


def test_power_flow_model_state_nodal_state_only(model: PowerGridModel):
    _, model_state = model.calculate_power_flow(get_model_state=[StateOutputRequest(nodal_state=True)])

    assert model_state is not None
    assert not model_state.y_bus_requested
    assert not model_state.jacobian_requested
    assert model_state.nodal_state_requested
    group = model_state.groups[0]
    assert group.y_bus is None
    assert group.jacobians == ()
    assert group.jacobian_structure is None
    assert group.nodal_states


def test_power_flow_model_state_mapping_with_link_reduction():
    case_dir = Path(__file__).parent.parent / "data" / "power_flow" / "three-winding-transformer"
    input_data = json_deserialize_from_file(file_path=case_dir / "input.json")
    input_data[CT.three_winding_transformer][AT.status_1] = 1
    input_data[CT.three_winding_transformer][AT.status_2] = 1
    input_data[CT.three_winding_transformer][AT.status_3] = 1

    extra_node = initialize_array(DT.input, CT.node, 1)
    extra_node[AT.id] = 8
    extra_node[AT.u_rated] = 138000.0
    input_data[CT.node] = np.concatenate((input_data[CT.node], extra_node))

    link = initialize_array(DT.input, CT.link, 1)
    link[AT.id] = 9
    link[AT.from_node] = 1
    link[AT.to_node] = 8
    link[AT.from_status] = 1
    link[AT.to_status] = 1
    input_data[CT.link] = link

    _, state = PowerGridModel(input_data).calculate_power_flow(get_model_state=True)

    assert state is not None
    assert state.input_node_id.tolist() == [1, 2, 3, 8]
    assert state.input_node_group[0] == state.input_node_group[3]
    assert state.input_node_bus[0] == state.input_node_bus[3]
    assert len(state.groups) == 1
    mapping = state.groups[0].mapping
    synthetic_buses = np.flatnonzero(mapping.bus_kind == ModelStateBusKind.synthetic_branch3)
    assert synthetic_buses.size == 1
    assert mapping.origin_branch3_id[synthetic_buses[0]] == input_data[CT.three_winding_transformer][AT.id][0]


def test_power_flow_model_state_batch_requests(model: PowerGridModel, update_batch):
    _, states = model.calculate_power_flow(
        update_data=update_batch,
        get_model_state=[
            StateOutputRequest(y_bus=True),
            StateOutputRequest(jacobian=True),
        ],
    )

    assert isinstance(states, list)
    assert len(states) == 2  # noqa: PLR2004
    assert states[0] is not None
    assert states[0].y_bus_requested
    assert states[0].groups[0].y_bus is not None
    assert states[0].groups[0].jacobians == ()
    assert states[0].groups[0].nodal_states == ()
    assert states[0].groups[0].jacobian_structure is None
    assert states[1] is not None
    assert states[1].jacobian_requested
    assert not states[1].nodal_state_requested
    assert states[1].groups[0].y_bus is None
    assert states[1].groups[0].jacobians
    assert states[1].groups[0].nodal_states == ()


def test_power_flow_model_state_request_count_must_match_batch(model: PowerGridModel, update_batch):
    with pytest.raises(ValueError, match="Expected 2 model state requests"):
        model.calculate_power_flow(update_data=update_batch, get_model_state=[StateOutputRequest(y_bus=True)])


@pytest.mark.parametrize("calculation_method", ["newton_raphson", "iterative_current"])
def test_node_initial_voltage_start(input_row, calculation_method):
    input_data = deepcopy(input_row)
    node = initialize_array(DT.input, CT.node, 2)
    node[AT.id] = [0, 4]
    node[AT.u_rated] = [100.0, 100.0]
    input_data[CT.node] = node

    line = initialize_array(DT.input, CT.line, 1)
    line[AT.id] = 3
    line[AT.from_node] = 0
    line[AT.to_node] = 4
    line[AT.from_status] = 1
    line[AT.to_status] = 1
    line[AT.r1] = 0.1
    line[AT.x1] = 0.2
    line[AT.c1] = 0.0
    line[AT.tan1] = 0.0
    line[AT.r0] = 0.3
    line[AT.x0] = 0.4
    line[AT.c0] = 0.0
    line[AT.tan0] = 0.0
    line[AT.i_n] = 100.0
    input_data[CT.line] = line
    input_data[CT.sym_load][AT.node] = 4

    custom_input_data = deepcopy(input_data)
    custom_input_data[CT.node][AT.u_pu] = [0.95, 0.7]
    custom_input_data[CT.node][AT.u_angle] = [0.05, -0.1]

    default_result = PowerGridModel(input_data).calculate_power_flow(
        calculation_method=calculation_method, max_iterations=1, error_tolerance=1e6
    )
    custom_result = PowerGridModel(custom_input_data).calculate_power_flow(
        calculation_method=calculation_method, max_iterations=1, error_tolerance=1e6
    )
    assert not np.allclose(default_result[CT.node][AT.u_pu], custom_result[CT.node][AT.u_pu])


def test_linear_current_ignores_custom_initial_voltage(input_row):
    custom_input = deepcopy(input_row)
    custom_input[CT.node][AT.u_pu] = 0.7
    custom_input[CT.node][AT.u_angle] = 1.0

    default_result = PowerGridModel(input_row).calculate_power_flow(calculation_method="linear_current")
    custom_result = PowerGridModel(custom_input).calculate_power_flow(calculation_method="linear_current")

    np.testing.assert_allclose(custom_result[CT.node][AT.u_pu], default_result[CT.node][AT.u_pu])
    np.testing.assert_allclose(custom_result[CT.node][AT.u_angle], default_result[CT.node][AT.u_angle])


def test_initial_voltage_averages_nodes_joined_by_link(input_row):
    input_data = deepcopy(input_row)
    node = initialize_array(DT.input, CT.node, 2)
    node[AT.id] = [0, 4]
    node[AT.u_rated] = [100.0, 100.0]
    input_data[CT.node] = node

    link = initialize_array(DT.input, CT.link, 1)
    link[AT.id] = 3
    link[AT.from_node] = 0
    link[AT.to_node] = 4
    link[AT.from_status] = 1
    link[AT.to_status] = 1
    input_data[CT.link] = link
    input_data[CT.sym_load][AT.node] = 4

    two_starts = deepcopy(input_data)
    two_starts[CT.node][AT.u_pu] = [0.8, 1.0]
    two_starts[CT.node][AT.u_angle] = [0.0, 0.0]
    one_averaged_start = deepcopy(input_data)
    one_averaged_start[CT.node][AT.u_pu] = [0.9, np.nan]
    one_averaged_start[CT.node][AT.u_angle] = [0.0, np.nan]

    two_start_result = PowerGridModel(two_starts).calculate_power_flow(
        calculation_method="iterative_current", max_iterations=1, error_tolerance=1e6
    )
    one_start_result = PowerGridModel(one_averaged_start).calculate_power_flow(
        calculation_method="iterative_current", max_iterations=1, error_tolerance=1e6
    )
    np.testing.assert_allclose(two_start_result[CT.node][AT.u_pu], one_start_result[CT.node][AT.u_pu])

    load_update = initialize_array(DT.update, CT.sym_load, (2, 1))
    load_update[AT.id] = [[2], [2]]
    load_update[AT.q_specified] = [[100.0], [110.0]]
    update_data = {CT.sym_load: load_update}
    cold_result = PowerGridModel(input_data).calculate_power_flow(
        update_data=update_data,
        experimental_features=ExperimentalFeatures.enabled,
    )
    warm_result = PowerGridModel(input_data).calculate_power_flow(
        update_data=update_data,
        batch_initialization=BatchInitialization.previous_scenario,
        experimental_features=ExperimentalFeatures.enabled,
    )
    np.testing.assert_allclose(warm_result[CT.node][AT.u_pu], cold_result[CT.node][AT.u_pu], atol=1e-8)


def test_batch_initialization_with_three_winding_transformer():
    case_dir = Path(__file__).parent.parent / "data" / "power_flow" / "three-winding-transformer"
    input_data = json_deserialize_from_file(file_path=case_dir / "input.json")
    update_data = json_deserialize_from_file(file_path=case_dir / "update_batch.json")

    cold_result = PowerGridModel(input_data).calculate_power_flow(
        update_data=update_data,
        experimental_features=ExperimentalFeatures.enabled,
    )
    warm_result = PowerGridModel(input_data).calculate_power_flow(
        update_data=update_data,
        batch_initialization=BatchInitialization.previous_scenario,
        experimental_features=ExperimentalFeatures.enabled,
    )

    np.testing.assert_allclose(warm_result[CT.node][AT.u_pu], cold_result[CT.node][AT.u_pu], atol=1e-8)


def test_simple_permanent_update(model: PowerGridModel, update_batch, sym_output_batch):
    model.update(update_data=get_dataset_scenario(update_batch, 0))  # single permanent model update
    result = model.calculate_power_flow()
    expected_result = get_dataset_scenario(sym_output_batch, 0)
    compare_result(result, expected_result, rtol=0.0, atol=1e-8)


def test_update_error(model: PowerGridModel):
    load_update = initialize_array(DT.update, CT.sym_load, 1)
    load_update[AT.id] = 5
    update_data = {CT.sym_load: load_update}
    with pytest.raises(PowerGridError, match="The id cannot be found:"):
        model.update(update_data=update_data)
    update_data_col = compatibility_convert_row_columnar_dataset(
        update_data, ComponentAttributeFilterOptions.relevant, DT.update
    )
    with pytest.raises(PowerGridError, match="The id cannot be found:"):
        model.update(update_data=update_data_col)


def test_copy_model(model: PowerGridModel, sym_output):
    model_2 = copy(model)
    result = model_2.calculate_power_flow()
    compare_result(result, sym_output, rtol=0.0, atol=1e-8)


def test_deepcopy_model(model: PowerGridModel, empty_model: PowerGridModel, sym_output, update_batch, sym_output_batch):
    # list containing different models twice
    model_list = [model, empty_model, model, empty_model]

    new_model_list = deepcopy(model_list)

    # check if identities are as expected
    assert id(new_model_list[0]) != id(model_list[0])
    assert id(new_model_list[1]) != id(model_list[1])
    assert id(new_model_list[0]) != id(new_model_list[1])
    assert id(new_model_list[0]) == id(new_model_list[2])
    assert id(new_model_list[1]) == id(new_model_list[3])

    # check if the deepcopied objects are really independent from the original ones
    # by modifying the copies and seeing if the original one is impacted by this change
    new_model_list[0].update(update_data=get_dataset_scenario(update_batch, 0))

    new_expected_result = get_dataset_scenario(sym_output_batch, 0)
    new_result_0 = new_model_list[0].calculate_power_flow()
    compare_result(new_result_0, new_expected_result, rtol=0.0, atol=1e-8)
    # at index 0 and 2 should be the same objects, check if changing the object at index 0
    # and obtaining a power flow result is ident to the result at index 2
    new_result_2 = new_model_list[2].calculate_power_flow()
    compare_result(new_result_2, new_expected_result, rtol=0.0, atol=1e-8)

    result = model.calculate_power_flow()
    compare_result(result, sym_output, rtol=0.0, atol=1e-8)


def test_repr_and_str(model: PowerGridModel, empty_model: PowerGridModel):
    repr_empty_model_expected = "PowerGridModel (0 components)\n"
    assert repr(empty_model) == repr_empty_model_expected
    assert str(empty_model) == repr_empty_model_expected

    repr_model_expected = "PowerGridModel (3 components)\n  - node: 1\n  - source: 1\n  - sym_load: 1\n"
    assert repr(model) == repr_model_expected
    assert str(model) == repr_model_expected


def test_get_indexer(model: PowerGridModel):
    ids = np.array([2, 2])
    expected_indexer = np.array([0, 0])
    indexer = model.get_indexer(component_type=CT.sym_load, ids=ids)
    np.testing.assert_allclose(expected_indexer, indexer)


def test_batch_power_flow(model: PowerGridModel, update_batch: BatchDataset, sym_output_batch):
    result = model.calculate_power_flow(update_data=update_batch)
    compare_result(result, sym_output_batch, rtol=0.0, atol=1e-8)


@pytest.mark.parametrize(
    ("symmetric", "calculation_method"),
    [(True, "newton_raphson"), (False, "newton_raphson"), (True, "iterative_current")],
)
def test_batch_initialization_previous_scenario(input, symmetric, calculation_method):
    source_update = initialize_array(DT.update, CT.source, 2)
    source_update[AT.id] = [1, 1]
    source_update[AT.u_ref] = [0.5, 0.5]
    load_update = initialize_array(DT.update, CT.sym_load, 2)
    load_update[AT.id] = [2, 2]
    load_update[AT.q_specified] = [100.0, 110.0]
    update_data = {
        CT.source: {"data": source_update, "indptr": np.array([0, 1, 2])},
        CT.sym_load: {"data": load_update, "indptr": np.array([0, 1, 2])},
    }

    cold_logger = Logger(LoggerType.info)
    with cold_logger:
        cold_result = PowerGridModel(input).calculate_power_flow(
            update_data=update_data,
            symmetric=symmetric,
            calculation_method=calculation_method,
            experimental_features=ExperimentalFeatures.enabled,
        )
    warm_logger = Logger(LoggerType.info)
    with warm_logger:
        warm_result = PowerGridModel(input).calculate_power_flow(
            update_data=update_data,
            symmetric=symmetric,
            calculation_method=calculation_method,
            batch_initialization=BatchInitialization.previous_scenario,
            experimental_features=ExperimentalFeatures.enabled,
        )
    compare_result(warm_result, cold_result, rtol=1e-8, atol=1e-8)
    if symmetric and calculation_method == "newton_raphson":
        n_cold_iterations = len(re.findall(r"Iteration\s+\d+:", cold_logger.output))
        n_warm_iterations = len(re.findall(r"Iteration\s+\d+:", warm_logger.output))
        assert n_warm_iterations < n_cold_iterations


def test_batch_initialization_extends_convergence_on_load_ramp(input_row):
    input_data = deepcopy(input_row)
    node = initialize_array(DT.input, CT.node, 2)
    node[AT.id] = [0, 4]
    node[AT.u_rated] = [100.0, 100.0]
    input_data[CT.node] = node

    line = initialize_array(DT.input, CT.line, 1)
    line[AT.id] = 3
    line[AT.from_node] = 0
    line[AT.to_node] = 4
    line[AT.from_status] = 1
    line[AT.to_status] = 1
    line[AT.r1] = 0.1
    line[AT.x1] = 0.2
    line[AT.c1] = 0.0
    line[AT.tan1] = 0.0
    line[AT.r0] = 0.3
    line[AT.x0] = 0.4
    line[AT.c0] = 0.0
    line[AT.tan0] = 0.0
    line[AT.i_n] = 100.0
    input_data[CT.line] = line
    input_data[CT.sym_load][AT.node] = 4
    input_data[CT.sym_load][AT.q_specified] = 0.0

    q_values = np.linspace(50.0, 600.0, 12)
    load_update = initialize_array(DT.update, CT.sym_load, (len(q_values), 1))
    load_update[AT.id] = np.full((len(q_values), 1), 2)
    load_update[AT.q_specified] = q_values.reshape(-1, 1)
    update_data = {CT.sym_load: load_update}

    batch_errors = []
    for batch_initialization in (BatchInitialization.independent, BatchInitialization.previous_scenario):
        model = PowerGridModel(input_data)
        model.calculate_power_flow(
            update_data=update_data,
            batch_initialization=batch_initialization,
            experimental_features=ExperimentalFeatures.enabled,
            max_iterations=5,
            continue_on_batch_error=True,
        )
        batch_errors.append(model.batch_error)

    assert batch_errors[0] is not None
    np.testing.assert_array_equal(batch_errors[0].failed_scenarios, [11])
    assert batch_errors[1] is None


def test_batch_initialization_resets_after_failed_scenario(input):
    source_update = initialize_array(DT.update, CT.source, 3)
    source_update[AT.id] = [1, 1, 1]
    source_update[AT.u_ref] = [0.5, 0.5, 0.5]
    load_update = initialize_array(DT.update, CT.sym_load, 3)
    load_update[AT.id] = [2, 999, 2]
    load_update[AT.q_specified] = [100.0, 100.0, 110.0]
    update_data = {
        CT.source: {"data": source_update, "indptr": np.array([0, 1, 2, 3])},
        CT.sym_load: {"data": load_update, "indptr": np.array([0, 1, 2, 3])},
    }

    iteration_counts = []
    results = []
    errors = []
    for batch_initialization in (BatchInitialization.independent, BatchInitialization.previous_scenario):
        model = PowerGridModel(input)
        logger = Logger(LoggerType.info)
        with logger:
            results.append(
                model.calculate_power_flow(
                    update_data=update_data,
                    continue_on_batch_error=True,
                    batch_initialization=batch_initialization,
                    experimental_features=ExperimentalFeatures.enabled,
                )
            )
        iteration_counts.append(re.findall(r"Tag:3253: (\d+)", logger.output))
        errors.append(model.batch_error)

    assert errors[0] is not None
    assert errors[1] is not None
    assert iteration_counts[0][-1] == iteration_counts[1][-1]
    np.testing.assert_array_equal(errors[1].failed_scenarios, [1])
    np.testing.assert_array_equal(errors[1].succeeded_scenarios, [0, 2])
    compare_result(
        {CT.node: results[1][CT.node][errors[1].succeeded_scenarios]},
        {CT.node: results[0][CT.node][errors[0].succeeded_scenarios]},
        rtol=1e-8,
        atol=1e-8,
    )


def test_batch_initialization_with_topology_change(input_row):
    input_data = deepcopy(input_row)
    node = initialize_array(DT.input, CT.node, 3)
    node[AT.id] = [0, 4, 5]
    node[AT.u_rated] = [100.0, 100.0, 100.0]
    input_data[CT.node] = node

    line = initialize_array(DT.input, CT.line, 2)
    line[AT.id] = [3, 6]
    line[AT.from_node] = [0, 4]
    line[AT.to_node] = [4, 5]
    line[AT.from_status] = [1, 1]
    line[AT.to_status] = [1, 1]
    line[AT.r1] = [0.1, 0.1]
    line[AT.x1] = [0.2, 0.2]
    line[AT.c1] = [0.0, 0.0]
    line[AT.tan1] = [0.0, 0.0]
    line[AT.r0] = [0.3, 0.3]
    line[AT.x0] = [0.4, 0.4]
    line[AT.c0] = [0.0, 0.0]
    line[AT.tan0] = [0.0, 0.0]
    line[AT.i_n] = [100.0, 100.0]
    input_data[CT.line] = line
    input_data[CT.sym_load][AT.node] = 5
    input_data[CT.sym_load][AT.q_specified] = 50.0

    line_update = initialize_array(DT.update, CT.line, (3, 2))
    line_update[AT.id] = [[3, 6], [3, 6], [3, 6]]
    line_update[AT.from_status] = [[1, 1], [1, 1], [1, 1]]
    line_update[AT.to_status] = [[1, 1], [1, 0], [1, 1]]
    update_data = {CT.line: line_update}

    cold_result = PowerGridModel(input_data).calculate_power_flow(
        update_data=update_data,
        experimental_features=ExperimentalFeatures.enabled,
    )
    warm_result = PowerGridModel(input_data).calculate_power_flow(
        update_data=update_data,
        batch_initialization=BatchInitialization.previous_scenario,
        experimental_features=ExperimentalFeatures.enabled,
    )

    np.testing.assert_allclose(warm_result[CT.node][AT.u_pu][[0, 2]], cold_result[CT.node][AT.u_pu][[0, 2]])
    assert warm_result[CT.node][AT.energized][1, 2] == 0
    assert warm_result[CT.node][AT.energized][2, 2] == 1


def test_batch_initialization_requires_experimental_features(input, update_batch):
    with pytest.raises(PowerGridError, match="Batch initialization from the previous power-flow scenario"):
        PowerGridModel(input).calculate_power_flow(
            update_data=update_batch,
            batch_initialization=BatchInitialization.previous_scenario,
        )


def test_batch_initialization_is_ignored_for_single_calculation(input):
    result = PowerGridModel(input).calculate_power_flow(batch_initialization=BatchInitialization.previous_scenario)
    assert np.isfinite(result[CT.node][AT.u_pu]).all()


def test_node_initial_voltage_update_batch(input):
    node_update = initialize_array(DT.update, CT.node, (1, 1))
    node_update[AT.id] = [[0]]
    node_update[AT.u_pu] = [[0.95]]
    node_update[AT.u_angle] = [[0.05]]

    result = PowerGridModel(input).calculate_power_flow(
        update_data={CT.node: node_update},
        experimental_features=ExperimentalFeatures.enabled,
    )
    assert np.isfinite(result[CT.node][AT.u_pu]).all()


def test_previous_scenario_start_precedes_node_voltage_update(input_row):
    input_data = deepcopy(input_row)
    node = initialize_array(DT.input, CT.node, 2)
    node[AT.id] = [0, 4]
    node[AT.u_rated] = [100.0, 100.0]
    input_data[CT.node] = node

    line = initialize_array(DT.input, CT.line, 1)
    line[AT.id] = 3
    line[AT.from_node] = 0
    line[AT.to_node] = 4
    line[AT.from_status] = 1
    line[AT.to_status] = 1
    line[AT.r1] = 0.1
    line[AT.x1] = 0.2
    line[AT.c1] = 0.0
    line[AT.tan1] = 0.0
    line[AT.r0] = 0.3
    line[AT.x0] = 0.4
    line[AT.c0] = 0.0
    line[AT.tan0] = 0.0
    line[AT.i_n] = 100.0
    input_data[CT.line] = line
    input_data[CT.sym_load][AT.node] = 4
    input_data[CT.sym_load][AT.q_specified] = 50.0

    load_update = initialize_array(DT.update, CT.sym_load, (2, 1))
    load_update[AT.id] = [[2], [2]]
    load_update[AT.q_specified] = [[50.0], [55.0]]
    node_update = initialize_array(DT.update, CT.node, (2, 1))
    node_update[AT.id] = [[4], [4]]
    node_update[AT.u_pu] = [[1.0], [0.2]]
    node_update[AT.u_angle] = [[0.0], [2.4]]

    iteration_counts = []
    for update_data in (
        {CT.sym_load: load_update},
        {CT.sym_load: load_update, CT.node: node_update},
    ):
        logger = Logger(LoggerType.info)
        with logger:
            PowerGridModel(input_data).calculate_power_flow(
                update_data=update_data,
                batch_initialization=BatchInitialization.previous_scenario,
                experimental_features=ExperimentalFeatures.enabled,
            )
        iteration_counts.append(re.findall(r"Tag:3253: (\d+)", logger.output))

    assert iteration_counts[0]
    assert iteration_counts[1]
    assert iteration_counts[0][-1] == iteration_counts[1][-1]


def test_node_initial_voltage_update_batch_requires_experimental_features(input):
    node_update = initialize_array(DT.update, CT.node, (1, 1))
    node_update[AT.id] = [[0]]
    node_update[AT.u_pu] = [[0.95]]
    node_update[AT.u_angle] = [[0.05]]

    with pytest.raises(PowerGridError, match="Updating node initial voltage in a batch"):
        PowerGridModel(input).calculate_power_flow(update_data={CT.node: node_update})


def test_node_initial_voltage_update_in_second_batch_dimension_requires_experimental_features(input):
    source_update = initialize_array(DT.update, CT.source, (1, 1))
    source_update[AT.id] = [[1]]
    source_update[AT.u_ref] = [[1.0]]
    node_update = initialize_array(DT.update, CT.node, (1, 1))
    node_update[AT.id] = [[0]]
    node_update[AT.u_pu] = [[0.95]]

    with pytest.raises(PowerGridError, match="Updating node initial voltage in a batch"):
        PowerGridModel(input).calculate_power_flow(update_data=[{CT.source: source_update}, {CT.node: node_update}])


def test_results_fit_plain_numpy_annotations(model: PowerGridModel, update_batch_row: BatchDataset) -> None:
    # Users annotate results with plain numpy arrays. dict is invariant, so returning labelled arrays would make
    # these assignments fail static type checking; mypy checks this test.
    single: dict[CT, np.ndarray] = model.calculate_power_flow()
    columnar: dict[CT, dict[str, np.ndarray]] = model.calculate_power_flow(
        output_component_types=ComponentAttributeFilterOptions.relevant
    )
    batch: dict[CT, np.ndarray] = model.calculate_power_flow(update_data=update_batch_row)
    _, batch_states = model.calculate_power_flow(
        update_data=update_batch_row,
        get_model_state=True,
        calculation_initialization=CalculationInitialization.flat,
    )

    assert isinstance(single[CT.node], np.ndarray)
    assert isinstance(columnar[CT.node][AT.u], np.ndarray)
    assert batch[CT.node].shape == (2, 1)
    assert isinstance(batch_states, list)


def test_inputs_accept_plain_numpy_annotations(input_row, update_batch_row) -> None:
    # Users pass plain numpy data. The public entry points take the *Like dataset types, so these calls must keep
    # passing static type checking; mypy checks this test.
    plain_input: dict[CT, np.ndarray] = dict(input_row)
    plain_update: dict[CT, np.ndarray] = dict(update_batch_row)

    model = PowerGridModel(plain_input)
    batch = model.calculate_power_flow(update_data=plain_update)
    model.update(update_data=get_dataset_scenario(plain_update, 0))

    assert batch[CT.node].shape == (2, 1)
    assert validate_input_data(input_data=plain_input) is None
    assert validate_batch_data(input_data=plain_input, update_data=plain_update) is None


def test_construction_error(input):
    input[CT.sym_load][AT.id][0] = 0
    with pytest.raises(PowerGridError, match="Conflicting id detected:"):
        PowerGridModel(input)


def test_single_calculation_error(model: PowerGridModel):
    with pytest.raises(IterationDiverge, match="Iteration failed to converge after"):
        model.calculate_power_flow(max_iterations=1, error_tolerance=1e-100)
    with pytest.raises(InvalidCalculationMethod, match="The calculation method is invalid for this calculation!"):
        model.calculate_state_estimation(calculation_method="iterative_current")

    for calculation_method in ("linear", "newton_raphson", "iterative_current", "linear_current", "iterative_linear"):
        with pytest.raises(InvalidCalculationMethod):
            model.calculate_short_circuit(calculation_method=calculation_method)


def test_single_calculation_error_logs_attempted_iterations(model: PowerGridModel):
    logger = Logger(LoggerType.info)
    with logger, pytest.raises(IterationDiverge):
        model.calculate_power_flow(max_iterations=1, error_tolerance=1e-100)

    assert re.findall(r"Tag:3254: (\d+)", logger.output) == ["1"]


def test_batch_calculation_error(model: PowerGridModel, update_batch):
    # wrong id
    update_batch[CT.sym_load]["data"][AT.id][1] = 5
    # with error
    with pytest.raises(PowerGridBatchError) as e:
        model.calculate_power_flow(update_data=update_batch)
    error = e.value
    np.testing.assert_allclose(error.failed_scenarios, [1])
    np.testing.assert_allclose(error.succeeded_scenarios, [0])
    assert "The id cannot be found:" in error.error_messages[0]


def test_batch_calculation_error_releases_model_state(model: PowerGridModel, update_batch, monkeypatch):
    update_batch[CT.sym_load]["data"][AT.id][1] = 5
    released_state_outputs = []
    native_state_output: TypeAlias = model_state_module.StateOutputOwner  # noqa: UP040

    class TrackingStateOutputOwner(native_state_output):
        def close(self) -> None:
            if self.pointer:
                released_state_outputs.append(True)
            super().close()

    monkeypatch.setattr(power_grid_model_module, "StateOutputOwner", TrackingStateOutputOwner)
    try:
        model.calculate_power_flow(update_data=update_batch, get_model_state=True)
    except PowerGridBatchError:
        pass
    else:
        pytest.fail("Expected a batch calculation error")

    assert released_state_outputs == [True]


def test_batch_calculation_error_continue(model: PowerGridModel, update_batch, sym_output_batch):
    # wrong id
    update_batch[CT.sym_load]["data"][AT.id][1] = 5
    result, model_states = model.calculate_power_flow(
        update_data=update_batch,
        continue_on_batch_error=True,
        get_model_state=True,
    )
    # assert error
    error = model.batch_error
    assert error is not None
    np.testing.assert_allclose(error.failed_scenarios, [1])
    np.testing.assert_allclose(error.succeeded_scenarios, [0])
    assert "The id cannot be found:" in error.error_messages[0]
    assert isinstance(model_states, list)
    assert model_states[0] is not None
    assert model_states[1] is None
    # assert value result for scenario 0
    result = {CT.node: result[CT.node][error.succeeded_scenarios, :]}
    expected_result = {CT.node: sym_output_batch[CT.node][error.succeeded_scenarios, :]}
    compare_result(result, expected_result, rtol=0.0, atol=1e-8)
    # general error before the batch
    with pytest.raises(PowerGridError, match="The calculation method is invalid for this calculation!"):
        model.calculate_state_estimation(
            calculation_method="iterative_current",
            update_data={CT.source: initialize_array(DT.update, CT.source, shape=(5, 0))},
            continue_on_batch_error=True,
        )


def test_empty_input():
    node = initialize_array(DT.input, CT.node, 0)
    line = initialize_array(DT.input, CT.line, 0)
    sym_load = initialize_array(DT.input, CT.sym_load, 0)
    source = initialize_array(DT.input, CT.source, 0)

    input_data = {
        CT.node: node,
        CT.line: line,
        CT.sym_load: sym_load,
        CT.source: source,
    }

    assert_valid_input_data(input_data=input_data)
    model = PowerGridModel(input_data, system_frequency=50.0)

    result = model.calculate_power_flow()

    assert result == {}


@pytest.fixture
def input_sym_load_col(input_row):
    return compatibility_convert_row_columnar_dataset(
        input_row,
        {
            CT.node: None,
            CT.source: None,
            CT.sym_load: ComponentAttributeFilterOptions.relevant,
        },
        DT.input,
    )


@pytest.fixture(params=[pytest.param("input_row", id="input_row"), pytest.param("input_sym_load_col", id="input_col")])
def minimal_input(request):
    return request.getfixturevalue(request.param)


def update_sym_load_row():
    sym_load = initialize_array(DT.update, CT.sym_load, (2, 1))
    sym_load[AT.id] = [[2], [2]]
    sym_load[AT.q_specified] = [[100.0], [300.0]]
    return {CT.sym_load: sym_load}


def update_sym_load_row_optional_id():
    sym_load = initialize_array(DT.update, CT.sym_load, (2, 1))
    sym_load[AT.q_specified] = [[100.0], [300.0]]
    return {CT.sym_load: sym_load}


def update_sym_load_row_invalid_id():
    sym_load = initialize_array(DT.update, CT.sym_load, (2, 1))
    sym_load[AT.id] = [[2], [5]]
    sym_load[AT.q_specified] = [[100.0], [300.0]]
    return {CT.sym_load: sym_load}


def update_sym_load_col(update_sym_load_row):
    return compatibility_convert_row_columnar_dataset(
        update_sym_load_row, ComponentAttributeFilterOptions.relevant, DT.update
    )


def update_sym_load_sparse(update_data):
    return {
        CT.sym_load: {
            "data": update_data[CT.sym_load].reshape(-1),
            "indptr": np.array([0, 1, 2]),
        },
    }


@pytest.mark.parametrize(
    "minimal_update",
    [
        pytest.param(update_sym_load_row(), id="update_dense_row"),
        pytest.param(update_sym_load_col(update_sym_load_row()), id="update_dense_col"),
        pytest.param(update_sym_load_sparse(update_sym_load_row()), id="update_sparse_row"),
        pytest.param(update_sym_load_col(update_sym_load_sparse(update_sym_load_row())), id="update_sparse_col"),
    ],
)
def test_update_ids_batch(minimal_update, minimal_input):
    output_data = PowerGridModel(minimal_input).calculate_power_flow(update_data=minimal_update)
    np.testing.assert_almost_equal(output_data[CT.node][AT.u], np.array([[90.0], [70.0]]))


@pytest.mark.parametrize(
    "minimal_update",
    [
        pytest.param(update_sym_load_row_optional_id(), id="update_dense_row"),
        pytest.param(update_sym_load_col(update_sym_load_row_optional_id()), id="update_dense_col"),
        pytest.param(update_sym_load_sparse(update_sym_load_row_optional_id()), id="update_sparse_row"),
        pytest.param(
            update_sym_load_col(update_sym_load_sparse(update_sym_load_row_optional_id())), id="update_sparse_col"
        ),
    ],
)
def test_update_id_optional(minimal_update, minimal_input):
    output_data = PowerGridModel(minimal_input).calculate_power_flow(update_data=minimal_update)
    np.testing.assert_almost_equal(output_data[CT.node][AT.u], np.array([[90.0], [70.0]]))


def test_update_id_mixed(minimal_input):
    update_sym_load_no_id = initialize_array(DT.update, CT.sym_load, (3, 1))
    update_sym_load_no_id[AT.p_specified] = [[30e6], [15e5], [0]]

    update_source_indptr = np.array([0, 1, 1, 2])
    update_source = initialize_array(DT.update, CT.source, 2)
    update_source[AT.id] = 1
    update_source[AT.status] = 0

    update_batch = {
        CT.sym_load: update_sym_load_no_id,
        CT.source: {"indptr": update_source_indptr, "data": update_source},
    }

    _output_data = PowerGridModel(minimal_input).calculate_power_flow(update_data=update_batch)


@pytest.mark.parametrize(
    "minimal_update",
    [
        update_sym_load_row_invalid_id(),
        update_sym_load_col(update_sym_load_row_invalid_id()),
        update_sym_load_sparse(update_sym_load_row_invalid_id()),
        update_sym_load_col(update_sym_load_sparse(update_sym_load_row_invalid_id())),
    ],
)
def test_update_id_error(minimal_update, minimal_input):
    with pytest.raises(PowerGridBatchError) as e:
        PowerGridModel(minimal_input).calculate_power_flow(update_data=minimal_update)
    assert e.value.failed_scenarios == [1]
    assert "The id cannot be found: 5" in e.value.error_messages[0]


@pytest.fixture
def input_data__irrelevant_components_test():
    node = initialize_array(DT.input, CT.node, 2)
    node[AT.id] = np.array([1, 2])
    node[AT.u_rated] = [10000, 400]

    transformer = initialize_array(DT.input, CT.transformer, 1)
    transformer[AT.id] = [3]
    transformer[AT.from_node] = [1]
    transformer[AT.to_node] = [2]
    transformer[AT.from_status] = [1]
    transformer[AT.to_status] = [1]
    transformer[AT.u1] = [10000]
    transformer[AT.u2] = [400]
    transformer[AT.sn] = [100000]
    transformer[AT.uk] = [0.1]
    transformer[AT.pk] = [1000]
    transformer[AT.i0] = [1.0e-6]
    transformer[AT.p0] = [0.1]
    transformer[AT.winding_from] = [2]
    transformer[AT.winding_to] = [1]
    transformer[AT.clock] = [5]
    transformer[AT.tap_side] = [0]
    transformer[AT.tap_pos] = [3]
    transformer[AT.tap_min] = [-11]
    transformer[AT.tap_max] = [9]
    transformer[AT.tap_size] = [100]

    sym_load = initialize_array(DT.input, CT.sym_load, 1)
    sym_load[AT.id] = [4]
    sym_load[AT.node] = [2]
    sym_load[AT.status] = [1]
    sym_load[AT.type] = [LoadGenType.const_power]
    sym_load[AT.p_specified] = [1000.0]
    sym_load[AT.q_specified] = [200.0]

    source = initialize_array(DT.input, CT.source, 1)
    source[AT.id] = [5]
    source[AT.node] = [1]
    source[AT.status] = [1]
    source[AT.u_ref] = [1.0]

    sym_current_sensor = initialize_array(DT.input, CT.sym_current_sensor, 1)
    sym_current_sensor[AT.id] = [6]
    sym_current_sensor[AT.measured_object] = [3]
    sym_current_sensor[AT.measured_terminal_type] = [MeasuredTerminalType.branch_to]
    sym_current_sensor[AT.angle_measurement_type] = [AngleMeasurementType.local_angle]
    sym_current_sensor[AT.i_sigma] = [100]
    sym_current_sensor[AT.i_angle_sigma] = [0.1]
    sym_current_sensor[AT.i_measured] = [1000.0]
    sym_current_sensor[AT.i_angle_measured] = [0.2]

    sym_voltage_sensor = initialize_array(DT.input, CT.sym_voltage_sensor, 1)
    sym_voltage_sensor[AT.id] = [7]
    sym_voltage_sensor[AT.measured_object] = [1]
    sym_voltage_sensor[AT.u_sigma] = [1.0]
    sym_voltage_sensor[AT.u_measured] = [10000.0]

    return {
        CT.node: node,
        CT.transformer: transformer,
        CT.sym_load: sym_load,
        CT.source: source,
        CT.sym_current_sensor: sym_current_sensor,
        CT.sym_voltage_sensor: sym_voltage_sensor,
    }


@pytest.fixture
def input_data__voltage_regulator():
    voltage_regulator = initialize_array(DT.input, CT.voltage_regulator, 1)
    voltage_regulator[AT.id] = [8]
    voltage_regulator[AT.regulated_object] = [4]
    voltage_regulator[AT.status] = [1]
    voltage_regulator[AT.u_ref] = [1.05]
    return {CT.voltage_regulator: voltage_regulator}


@pytest.fixture
def input_data__transformer_tap_regulator():
    transformer_tap_regulator = initialize_array(DT.input, CT.transformer_tap_regulator, 1)
    transformer_tap_regulator[AT.id] = [8]
    transformer_tap_regulator[AT.regulated_object] = [3]
    transformer_tap_regulator[AT.status] = [1]
    transformer_tap_regulator[AT.control_side] = [BranchSide.to_side]
    transformer_tap_regulator[AT.u_set] = [400.0]
    transformer_tap_regulator[AT.u_band] = [20.0]
    return {CT.transformer_tap_regulator: transformer_tap_regulator}


@pytest.mark.parametrize("regulator_input", ["input_data__voltage_regulator", "input_data__transformer_tap_regulator"])
def test_irrelevant_components__power_flow(input_data__irrelevant_components_test, regulator_input, request):
    regulator = request.getfixturevalue(regulator_input)
    input_data = {**input_data__irrelevant_components_test, **regulator}
    model = PowerGridModel(input_data)
    result = model.calculate_power_flow()

    assert CT.transformer in result
    assert CT.sym_load in result
    assert CT.source in result
    assert CT.node in result
    assert CT.sym_voltage_sensor not in result
    assert CT.sym_current_sensor not in result
    if CT.voltage_regulator in regulator:
        assert CT.voltage_regulator in result
    else:
        assert CT.transformer_tap_regulator in result


@pytest.mark.parametrize("regulator_input", ["input_data__voltage_regulator", "input_data__transformer_tap_regulator"])
def test_irrelevant_components__state_estimation(input_data__irrelevant_components_test, regulator_input, request):
    regulator = request.getfixturevalue(regulator_input)
    input_data = {**input_data__irrelevant_components_test, **regulator}
    model = PowerGridModel(input_data)
    result = model.calculate_state_estimation()

    assert CT.transformer in result
    assert CT.sym_load in result
    assert CT.source in result
    assert CT.node in result
    assert CT.sym_voltage_sensor in result
    assert CT.sym_current_sensor in result
    assert CT.voltage_regulator not in result
    assert CT.transformer_tap_regulator not in result


@pytest.mark.parametrize("regulator_input", ["input_data__voltage_regulator", "input_data__transformer_tap_regulator"])
def test_irrelevant_components__short_circuit(input_data__irrelevant_components_test, regulator_input, request):
    regulator = request.getfixturevalue(regulator_input)
    input_data = {**input_data__irrelevant_components_test, **regulator}
    model = PowerGridModel(input_data)
    result = model.calculate_short_circuit()

    assert CT.transformer in result
    assert CT.sym_load in result
    assert CT.source in result
    assert CT.node in result
    assert CT.voltage_regulator not in result
    assert CT.transformer_tap_regulator not in result
    assert CT.transformer_tap_regulator not in result
    assert CT.sym_voltage_sensor not in result
    assert CT.sym_current_sensor not in result
