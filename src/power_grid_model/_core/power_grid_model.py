# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

"""
Main power grid model class
"""

import itertools
from collections.abc import Sequence
from ctypes import pointer
from enum import IntEnum
from math import prod
from typing import Any, Literal, cast, overload

import numpy as np

from power_grid_model._core._v2_compatibility import (
    deprecate_output_component,
    deprecate_positional_arguments as _deprecate_positional_arguments,
)
from power_grid_model._core.data_handling import (
    create_output_data,
    get_output_type,
    prepare_input_view,
    prepare_output_view,
    prepare_update_view,
)
from power_grid_model._core.data_types import (
    BatchDatasetLike,
    Dataset,
    DatasetLike,
    DenseBatchColumnarOutputDataset,
    DenseBatchOutputDataset,
    DenseBatchRowBasedOutputDataset,
    SingleColumnarOutputDataset,
    SingleDatasetLike,
    SingleOutputDataset,
    SingleRowBasedOutputDataset,
    SingleRowBasedResult,
)
from power_grid_model._core.dataset_definitions import (
    ComponentType,
    ComponentTypeLike,
    ComponentTypeVar,
    _map_to_component_types,
    _str_to_component_type,
)
from power_grid_model._core.enum import (
    BatchInitialization,
    CalculationInitialization,
    CalculationMethod,
    CalculationType,
    ComponentAttributeFilterOptions,
    ExperimentalFeatures,
    ShortCircuitVoltageScaling,
    TapChangingStrategy,
    _ExperimentalFeatures,
)
from power_grid_model._core.error_handling import PowerGridBatchError, assert_no_error, handle_errors
from power_grid_model._core.index_integer import IdNp, IdxNp
from power_grid_model._core.model_state import (
    ModelState,
    StateOutputOwner,
    StateOutputRequest,
    build_model_states,
)
from power_grid_model._core.options import Options
from power_grid_model._core.power_grid_core import (
    ConstDatasetPtr,
    IDPtr,
    IdxPtr,
    ModelPtr,
    StateOutputPtr,
    StateOutputRequestC,
    get_power_grid_core as get_pgc,
)
from power_grid_model._core.typing import ComponentAttributeMapping, ComponentAttributeMappingDict

_SENSORS = frozenset(
    {
        ComponentType.sym_voltage_sensor,
        ComponentType.asym_voltage_sensor,
        ComponentType.sym_power_sensor,
        ComponentType.asym_power_sensor,
        ComponentType.sym_current_sensor,
        ComponentType.asym_current_sensor,
    }
)
_REGULATORS = frozenset({ComponentType.transformer_tap_regulator, ComponentType.voltage_regulator})
_EXCLUDED_OUTPUT_COMPONENTS = {
    CalculationType.power_flow: _SENSORS | {ComponentType.fault},
    CalculationType.state_estimation: _REGULATORS | {ComponentType.fault},
    CalculationType.short_circuit: _SENSORS | _REGULATORS,
}
"""Components for which a calculation type produces no output."""


def _prepare_state_requests(
    request: bool | Sequence[StateOutputRequest], batch_size: int
) -> list[StateOutputRequest] | None:
    if request is False:
        return None
    if request is True:
        return [StateOutputRequest(y_bus=True, jacobian=True, nodal_state=True) for _ in range(batch_size)]
    requests = list(request)
    if len(requests) != batch_size:
        raise ValueError(f"Expected {batch_size} model state requests, got {len(requests)}.")
    if any(not isinstance(item, StateOutputRequest) for item in requests):
        raise TypeError("Each model state request must be a StateOutputRequest instance.")
    return requests


class PowerGridModel:
    """
    Main class for Power Grid Model
    """

    _model_ptr: ModelPtr
    _all_component_count: dict[ComponentType, int] | None
    _batch_error: PowerGridBatchError | None

    @property
    def batch_error(self) -> PowerGridBatchError | None:
        """
        Get the batch error object, if present, after a batch calculation with errors.

        Also works when continue_on_batch_error was set to True during the calculation.

        Returns:
            Batch error object, or None
        """
        return self._batch_error

    @property
    def _model(self):
        if not self._model_ptr:
            raise TypeError("You have an empty instance of PowerGridModel!")
        return self._model_ptr

    @property
    def all_component_count(self) -> dict[ComponentType, int]:
        """
        Get amount of elements per component type.
        If the count for a component type is zero, it will not be in the returned dictionary.

        Returns:
            A dictionary with

                - key: Component type name
                - value: Integer count of elements of this type
        """
        if self._all_component_count is None:
            raise TypeError("You have an empty instance of PowerGridModel!")
        return self._all_component_count

    def copy(self) -> "PowerGridModel":
        """
        Copy the current model

        Returns:
            A copy of PowerGridModel
        """
        new_model = PowerGridModel.__new__(PowerGridModel)
        new_model._model_ptr = get_pgc().copy_model(self._model)
        assert_no_error()
        new_model._all_component_count = self._all_component_count
        return new_model

    def __copy__(self) -> "PowerGridModel":
        return self.copy()

    def __deepcopy__(self, memo: dict[int, Any]) -> "PowerGridModel":
        # PowerGridModel.copy makes already a deepcopy
        new_model = self.copy()

        # memorize that this object (self) has been deepcopied
        memo[id(self)] = new_model

        return new_model

    def __repr__(self) -> str:
        """Return a string representation of the current model.

        This includes the total number of components and the number of components per component type of the model.

        Returns:
            String representation of the model
        """
        try:
            component_count = self.all_component_count
        except TypeError:
            component_count = {}

        message = f"{self.__class__.__name__} ({sum(component_count.values())} components)\n"

        for component_type, number in component_count.items():
            message += f"  - {component_type.value}: {number}\n"

        return message

    def __new__(cls, *_args, **_kwargs):
        instance = super().__new__(cls)
        instance._model_ptr = ModelPtr()
        instance._all_component_count = None
        return instance

    @overload  # TODO(mgovers): v2: make this the only remaining overload
    def __init__(self, input_data: SingleDatasetLike, *, system_frequency: float = 50.0): ...
    @overload  # TODO(mgovers): v2: remove this legacy overload
    def __init__(self, input_data: SingleDatasetLike, system_frequency: float): ...
    @_deprecate_positional_arguments  # TODO(mgovers): v2: remove this compatibility
    def __init__(self, input_data: SingleDatasetLike, *, system_frequency: float = 50.0):
        """
        Initialize the model from an input data set.

        Args:
            input_data: Input data dictionary

                - key: Component type
                - value: Component data with the correct type :class:`SingleComponentData`

            system_frequency: Frequency of the power system, default 50 Hz
        """
        # destroy old instance
        get_pgc().destroy_model(self._model_ptr)
        self._all_component_count = None
        # create new
        prepared_input = prepare_input_view(_map_to_component_types(input_data))
        self._model_ptr = get_pgc().create_model(system_frequency, input_data=prepared_input.get_dataset_ptr())
        assert_no_error()
        self._all_component_count = {k: v for k, v in prepared_input.get_info().total_elements().items() if v > 0}

    def update(self, *, update_data: DatasetLike):
        """
        Update the model with changes.

        The model will be in an invalid state if the update fails and should be discarded.

        Args:
            update_data: Update data dictionary

                - key: Component type
                - value: Component data with the correct type :class:`ComponentData` (single scenario or batch)

        Raises:
            PowerGridError if the update fails. The model is left in an invalid state and should be discarded.

        Returns:
            None
        """
        prepared_update = prepare_update_view(_map_to_component_types(update_data))
        get_pgc().update_model(self._model, prepared_update.get_dataset_ptr())
        assert_no_error()

    @overload  # TODO(mgovers): v2: make this the only remaining overload
    def get_indexer(self, *, component_type: ComponentTypeLike, ids: np.ndarray): ...
    @overload  # TODO(mgovers): v2: remove this legacy overload
    def get_indexer(self, component_type: ComponentTypeLike, ids: np.ndarray): ...
    @_deprecate_positional_arguments  # TODO(mgovers): v2: remove this compatibility
    def get_indexer(self, *, component_type: ComponentTypeLike, ids: np.ndarray):
        """
        Get array of indexers given array of ids for component type.

        This enables syntax like input_data[ComponentType.node][get_indexer(ids)]

        Args:
            component_type: Type of component
            ids: Array of ids

        Returns:
            Array of indexers, same shape as input array ids
        """
        component_type = _str_to_component_type(component_type)
        ids_c = np.ascontiguousarray(ids, dtype=IdNp).ctypes.data_as(IDPtr)
        indexer = np.empty_like(ids, dtype=IdxNp, order="C")
        indexer_c = indexer.ctypes.data_as(IdxPtr)
        size = ids.size
        # call c function
        get_pgc().get_indexer(self._model, component_type, size, ids_c, indexer_c)
        assert_no_error()
        return indexer

    def _get_output_component_count(self, calculation_type: CalculationType):
        excluded = _EXCLUDED_OUTPUT_COMPONENTS.get(calculation_type, frozenset())
        return {ComponentType[k]: v for k, v in self.all_component_count.items() if k not in excluded}

    def _construct_output(
        self,
        output_component_types: ComponentAttributeMapping,
        calculation_type: CalculationType,
        symmetric: bool,
        is_batch: Literal[True, False],
        batch_size: int,
    ) -> Dataset:
        all_component_count = self._get_output_component_count(calculation_type=calculation_type)
        return create_output_data(
            output_component_types=output_component_types,
            output_type=get_output_type(calculation_type=calculation_type, symmetric=symmetric),
            all_component_count=all_component_count,
            is_batch=is_batch,
            batch_size=batch_size,
        )

    @staticmethod
    def _options(**kwargs) -> Options:
        def as_enum_value(key_enum: str, type_: type[IntEnum]):
            if key_enum in kwargs:
                value_enum = kwargs[key_enum]
                if isinstance(value_enum, str):
                    kwargs[key_enum] = type_[value_enum]  # NOSONAR(S5864) IntEnum has __getitem__

        as_enum_value("calculation_method", CalculationMethod)
        as_enum_value("tap_changing_strategy", TapChangingStrategy)
        as_enum_value("short_circuit_voltage_scaling", ShortCircuitVoltageScaling)
        as_enum_value("calculation_initialization", CalculationInitialization)
        as_enum_value("batch_initialization", BatchInitialization)
        as_enum_value("experimental_features", _ExperimentalFeatures)

        opt = Options()
        for key, value in kwargs.items():
            setattr(opt, key, value.value if isinstance(value, IntEnum) else value)
        return opt

    def _handle_errors(self, continue_on_batch_error: bool, batch_size: int, decode_error: bool):
        self._batch_error = handle_errors(
            continue_on_batch_error=continue_on_batch_error,
            batch_size=batch_size,
            decode_error=decode_error,
        )

    @staticmethod
    def _deprecate_requested_output_components(
        output_component_types: ComponentAttributeMapping,
        calculation_type: CalculationType,
        experimental_features: _ExperimentalFeatures | str,
    ) -> None:
        if not isinstance(output_component_types, (list, set, dict)):
            return
        if isinstance(experimental_features, str):
            experimental_features = _ExperimentalFeatures.__members__[experimental_features]
        enforce = experimental_features == _ExperimentalFeatures.enabled
        excluded = _EXCLUDED_OUTPUT_COMPONENTS.get(calculation_type, frozenset())
        for component in map(_str_to_component_type, output_component_types):
            if component in excluded:
                # stacklevel points at the user's call to calculate_*()
                deprecate_output_component(calculation_type, component, enforce=enforce, stacklevel=6)

    def _calculate_impl(  # noqa: PLR0913
        self,
        *,
        calculation_type: CalculationType,
        symmetric: bool,
        update_data: DatasetLike | list[DatasetLike] | list[BatchDatasetLike] | None,
        output_component_types: ComponentAttributeMapping,
        options: Options,
        continue_on_batch_error: bool,
        decode_error: bool,
        experimental_features: _ExperimentalFeatures | str,
        get_model_state: bool | Sequence[StateOutputRequest] = False,
    ) -> Dataset | tuple[Dataset, ModelState | list[ModelState | None] | None]:
        """
        Core calculation routine

        Args:
            calculation_type:
            symmetric:
            update_data:
            output_component_types:
            options:
            continue_on_batch_error:
            decode_error:

        Returns:
        """
        self._batch_error = None
        self._deprecate_requested_output_components(
            output_component_types=output_component_types,
            calculation_type=calculation_type,
            experimental_features=experimental_features,
        )
        is_batch = update_data is not None
        if update_data is None:
            update_data = []
        elif not isinstance(update_data, list):
            update_data = [update_data]
        prepared_update = [prepare_update_view(_map_to_component_types(x)) for x in update_data]
        for this_dataset, next_dataset in itertools.pairwise(prepared_update):
            this_dataset.set_next_cartesian_product_dimension(next_dataset)
        update_ptr: ConstDatasetPtr = prepared_update[0].get_dataset_ptr() if prepared_update else ConstDatasetPtr()
        batch_size = prod(x.get_info().batch_size() for x in prepared_update)

        state_requests = _prepare_state_requests(get_model_state, batch_size)

        output_data = self._construct_output(
            output_component_types=output_component_types,
            calculation_type=calculation_type,
            symmetric=symmetric,
            is_batch=is_batch,
            batch_size=batch_size,
        )
        prepared_result = prepare_output_view(
            output_data=output_data,
            output_type=get_output_type(calculation_type=calculation_type, symmetric=symmetric),
        )

        # run calculation
        state_output = StateOutputPtr()
        if state_requests is None:
            get_pgc().calculate(
                self._model,
                options.opt,
                output_data=prepared_result.get_dataset_ptr(),
                update_data=update_ptr,
            )
        else:
            raw_requests = (StateOutputRequestC * batch_size)(
                *(
                    StateOutputRequestC(request.y_bus, request.jacobian, request.nodal_state)
                    for request in state_requests
                )
            )
            get_pgc().calculate_with_state(
                self._model,
                options.opt,
                prepared_result.get_dataset_ptr(),
                update_ptr,
                raw_requests,
                batch_size,
                pointer(state_output),
            )

        state_output_owner = StateOutputOwner(state_output) if state_output else None
        try:
            self._handle_errors(
                continue_on_batch_error=continue_on_batch_error,
                batch_size=batch_size,
                decode_error=decode_error,
            )
        except Exception:
            if state_output_owner is not None:
                state_output_owner.close()
            raise

        if state_requests is None:
            return output_data
        states: list[ModelState | None] = (
            build_model_states(state_output_owner) if state_output_owner else [None] * batch_size
        )
        model_state = states if is_batch else states[0]
        return output_data, model_state

    def _calculate_power_flow(  # noqa: PLR0913
        self,
        *,
        symmetric: bool = True,
        error_tolerance: float = 1e-8,
        max_iterations: int = 20,
        calculation_method: CalculationMethod | str = CalculationMethod.newton_raphson,
        update_data: DatasetLike | list[DatasetLike] | list[BatchDatasetLike] | None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
        tap_changing_strategy: TapChangingStrategy | str = TapChangingStrategy.disabled,
        calculation_initialization: CalculationInitialization | str = CalculationInitialization.default,
        batch_initialization: BatchInitialization | str = BatchInitialization.independent,
        get_model_state: bool | Sequence[StateOutputRequest] = False,
        experimental_features: _ExperimentalFeatures | str = _ExperimentalFeatures.disabled,
    ) -> Dataset | tuple[Dataset, ModelState | list[ModelState | None] | None]:
        calculation_type = CalculationType.power_flow
        options = self._options(
            calculation_type=calculation_type,
            symmetric=symmetric,
            error_tolerance=error_tolerance,
            max_iterations=max_iterations,
            calculation_method=calculation_method,
            tap_changing_strategy=tap_changing_strategy,
            calculation_initialization=calculation_initialization,
            batch_initialization=batch_initialization,
            threading=threading,
            experimental_features=experimental_features,
        )
        return self._calculate_impl(
            calculation_type=calculation_type,
            symmetric=symmetric,
            update_data=update_data,
            output_component_types=output_component_types,
            options=options,
            continue_on_batch_error=continue_on_batch_error,
            decode_error=decode_error,
            experimental_features=experimental_features,
            get_model_state=get_model_state,
        )

    def _calculate_state_estimation(  # noqa: PLR0913
        self,
        *,
        symmetric: bool = True,
        error_tolerance: float = 1e-8,
        max_iterations: int = 20,
        calculation_method: CalculationMethod | str = CalculationMethod.iterative_linear,
        update_data: DatasetLike | list[DatasetLike] | list[BatchDatasetLike] | None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
        experimental_features: _ExperimentalFeatures | str = _ExperimentalFeatures.disabled,
    ) -> Dataset:
        calculation_type = CalculationType.state_estimation
        options = self._options(
            calculation_type=calculation_type,
            symmetric=symmetric,
            error_tolerance=error_tolerance,
            max_iterations=max_iterations,
            calculation_method=calculation_method,
            threading=threading,
            experimental_features=experimental_features,
        )
        return cast(
            Dataset,
            self._calculate_impl(
                calculation_type=calculation_type,
                symmetric=symmetric,
                update_data=update_data,
                output_component_types=output_component_types,
                options=options,
                continue_on_batch_error=continue_on_batch_error,
                decode_error=decode_error,
                experimental_features=experimental_features,
            ),
        )

    def _calculate_short_circuit(  # noqa: PLR0913
        self,
        *,
        calculation_method: CalculationMethod | str = CalculationMethod.iec60909,
        update_data: DatasetLike | list[DatasetLike] | list[BatchDatasetLike] | None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ShortCircuitVoltageScaling.maximum,
        experimental_features: _ExperimentalFeatures | str = _ExperimentalFeatures.disabled,
    ) -> Dataset:
        calculation_type = CalculationType.short_circuit
        symmetric = False

        options = self._options(
            calculation_type=calculation_type,
            symmetric=symmetric,
            calculation_method=calculation_method,
            threading=threading,
            short_circuit_voltage_scaling=short_circuit_voltage_scaling,
            experimental_features=experimental_features,
        )
        return cast(
            Dataset,
            self._calculate_impl(
                calculation_type=calculation_type,
                symmetric=symmetric,
                update_data=update_data,
                output_component_types=output_component_types,
                options=options,
                continue_on_batch_error=continue_on_batch_error,
                decode_error=decode_error,
                experimental_features=experimental_features,
            ),
        )

    @overload
    def calculate_power_flow(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: set[ComponentTypeVar] | list[ComponentTypeVar] | None = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        tap_changing_strategy: TapChangingStrategy | str = ...,
        calculation_initialization: CalculationInitialization | str = ...,
        batch_initialization: BatchInitialization | str = ...,
        experimental_features: ExperimentalFeatures | str = ...,
    ) -> SingleRowBasedResult: ...
    @overload
    def calculate_power_flow(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeFilterOptions = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        tap_changing_strategy: TapChangingStrategy | str = ...,
        calculation_initialization: CalculationInitialization | str = ...,
        batch_initialization: BatchInitialization | str = ...,
        experimental_features: ExperimentalFeatures | str = ...,
    ) -> SingleColumnarOutputDataset: ...
    @overload
    def calculate_power_flow(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeMappingDict = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        tap_changing_strategy: TapChangingStrategy | str = ...,
        calculation_initialization: CalculationInitialization | str = ...,
        batch_initialization: BatchInitialization | str = ...,
        experimental_features: ExperimentalFeatures | str = ...,
    ) -> SingleOutputDataset: ...
    @overload
    def calculate_power_flow(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: set[ComponentTypeVar] | list[ComponentTypeVar] | None = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        tap_changing_strategy: TapChangingStrategy | str = ...,
        calculation_initialization: CalculationInitialization | str = ...,
        batch_initialization: BatchInitialization | str = ...,
        experimental_features: ExperimentalFeatures | str = ...,
    ) -> DenseBatchRowBasedOutputDataset: ...
    @overload
    def calculate_power_flow(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeFilterOptions = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        tap_changing_strategy: TapChangingStrategy | str = ...,
        calculation_initialization: CalculationInitialization | str = ...,
        batch_initialization: BatchInitialization | str = ...,
        experimental_features: ExperimentalFeatures | str = ...,
    ) -> DenseBatchColumnarOutputDataset: ...
    @overload
    def calculate_power_flow(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeMappingDict = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        tap_changing_strategy: TapChangingStrategy | str = ...,
        calculation_initialization: CalculationInitialization | str = ...,
        batch_initialization: BatchInitialization | str = ...,
        experimental_features: ExperimentalFeatures | str = ...,
    ) -> DenseBatchOutputDataset: ...
    @overload
    def calculate_power_flow(
        self,
        *,
        get_model_state: Literal[True] | Sequence[StateOutputRequest],
        symmetric: bool = True,
        error_tolerance: float = 1e-8,
        max_iterations: int = 20,
        calculation_method: CalculationMethod | str = CalculationMethod.newton_raphson,
        update_data: None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
        tap_changing_strategy: TapChangingStrategy | str = TapChangingStrategy.disabled,
        calculation_initialization: CalculationInitialization | str = CalculationInitialization.default,
        batch_initialization: BatchInitialization | str = BatchInitialization.independent,
        experimental_features: ExperimentalFeatures | str = ExperimentalFeatures.disabled,
    ) -> tuple[Dataset, ModelState | None]: ...
    @overload
    def calculate_power_flow(
        self,
        *,
        get_model_state: bool | Sequence[StateOutputRequest],
        symmetric: bool = True,
        error_tolerance: float = 1e-8,
        max_iterations: int = 20,
        calculation_method: CalculationMethod | str = CalculationMethod.newton_raphson,
        update_data: BatchDatasetLike | list[BatchDatasetLike] | None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
        tap_changing_strategy: TapChangingStrategy | str = TapChangingStrategy.disabled,
        calculation_initialization: CalculationInitialization | str = CalculationInitialization.default,
        batch_initialization: BatchInitialization | str = BatchInitialization.independent,
        experimental_features: ExperimentalFeatures | str = ExperimentalFeatures.disabled,
    ) -> Dataset | tuple[Dataset, ModelState | list[ModelState | None] | None]: ...

    def calculate_power_flow(  # noqa: PLR0913
        self,
        *,
        symmetric: bool = True,
        error_tolerance: float = 1e-8,
        max_iterations: int = 20,
        calculation_method: CalculationMethod | str = CalculationMethod.newton_raphson,
        update_data: BatchDatasetLike | list[BatchDatasetLike] | None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
        tap_changing_strategy: TapChangingStrategy | str = TapChangingStrategy.disabled,
        calculation_initialization: CalculationInitialization | str = CalculationInitialization.default,
        batch_initialization: BatchInitialization | str = BatchInitialization.independent,
        experimental_features: ExperimentalFeatures | str = ExperimentalFeatures.disabled,
        get_model_state: bool | Sequence[StateOutputRequest] = False,
    ) -> Dataset | tuple[Dataset, ModelState | list[ModelState | None] | None]:
        """
        Calculate power flow once with the current model attributes.
        Or calculate in batch with the given update dataset in batch.

        Args:
            symmetric (bool, optional): Whether to perform a three-phase symmetric calculation.

                - True: Three-phase symmetric calculation, even for asymmetric loads/generations (Default).
                - False: Three-phase asymmetric calculation.
            error_tolerance (float, optional): Error tolerance for voltage in p.u., applicable only when the
                calculation method is iterative.
            max_iterations (int, optional): Maximum number of iterations, applicable only when the calculation method
                is iterative.
            calculation_method (an enumeration or string): The calculation method to use.

                - newton_raphson: Use Newton-Raphson iterative method (default).
                - linear: Use linear method.
            update_data (dict, list of dict, optional):
                None: Calculate power flow once with the current model attributes.

                Or a dictionary for batch calculation with batch update.

                    - key: Component type name to be updated in batch.
                    - value:

                        - For dense (uniform) update batch (a 2D numpy structured array):

                            - Dimension 0: Each batch.
                            - Dimension 1: Each updated element per batch for this component type.
                        - For sparse (non-uniform) update batch (a dictionary containing two keys)::

                            - indptr: A 1D numpy int64 array with length n_batch + 1. Given batch number k, the
                              update array for this batch is data[indptr[k]:indptr[k + 1]]. This is the concept of
                              compressed sparse structure.
                              https://docs.scipy.org/doc/scipy/reference/generated/scipy.sparse.csr_matrix.html
                            - data: 1D numpy structured array in flat.
                Or a list of such dictionaries (batch datasets) to represent multiple dimensions of cartesian product.
                The calculation core will interpret these datasets as a cartesian product of all the scenarios.
                Each batch dataset in the list represents one dimension of the cartesian product.
                The output will then have row size equal to the product of the batch sizes of all these datasets,
                in 1D flat structure.
                E.g., if you have three batch datasets with batch sizes 2, 3, and 4 respectively,
                and the number of nodes is 5, the final output for nodes will have shape (2*3*4, 5).
            threading (int, optional): Applicable only for batch calculation.

                - < 0: Sequential
                - = 0: Parallel, use number of hardware threads
                - > 0: Specify number of parallel threads
            output_component_types (ComponentAttributeMapping):

                - None: Row based data for all component types.
                - set[ComponentTypeVar] or list[ComponentTypeVar]: Row based data for the specified component types.
                - ComponentAttributeFilterOptions: Columnar data for all component types.
                - ComponentAttributeMappingDict:
                    key: ComponentType
                    value:
                        - None: Row based data for the specified component types.
                        - ComponentAttributeFilterOptions: Columnar data for the specified component types.
                        - set[str] | list[str]: Columnar data for the specified component types and attributes.
            continue_on_batch_error (bool, optional):
                Continue the program (instead of throwing error) if some scenarios fail.
                You can still retrieve the errors and succeeded/failed scenarios via the batch_error.

                **WARNING:** The output is unspecified for failing scenarios.
            decode_error (bool, optional):
                Decode error messages to their derived types if possible.
            calculation_initialization (an enumeration or string): The start of the Newton-Raphson iteration;
                other calculation methods ignore it.

                - default: The default initialization of the calculation method (linear for Newton-Raphson).
                - linear: Start from a linear voltage guess, with loads and generators as constant admittances.
                - flat: Every node at 1 p.u. with the source reference angle and its phase shift, source nodes at
                  their reference voltage and voltage regulated nodes at their reference magnitude.
                - average_source: Every node at the average reference voltage of all sources with its phase shift,
                  as in the iterative current power flow.
            batch_initialization (an enumeration or string): Batch power-flow initialization strategy.
                `independent` initializes each scenario separately. Experimental `previous_scenario` starts a scenario
                from the previous successful scenario's converged voltages.
            experimental_features (an enumeration or string): Enable experimental calculation features. Set to
                `ExperimentalFeatures.enabled` to use `batch_initialization="previous_scenario"` or per-scenario node
                `u_pu`/`u_angle` updates.
            get_model_state (bool or sequence of StateOutputRequest, optional):
                Request typed native solver state. True requests Y-bus and Jacobian for every scenario; a sequence
                selects requested fields per flattened batch scenario. The sequence length must match the total
                scenario count. False preserves the output-only return.

        Returns:
            Dictionary of results of all components, or a tuple of (output, model state) when requested.

                - key: Component type name to be updated in batch.
                - value:

                    - For single calculation: 1D numpy structured array for the results of this component type.
                    - For batch calculation: 2D numpy structured array for the results of this component type.

                        - Dimension 0: Each batch.
                        - Dimension 1: The result of each element for this component type.

            **WARNING:** The output is unspecified for failing scenarios when continue_on_batch_error.

        Raises:
            Exception: In case an error in the core occurs and not continue_on_batch_error, an exception will be thrown.
        """
        return self._calculate_power_flow(
            symmetric=symmetric,
            error_tolerance=error_tolerance,
            max_iterations=max_iterations,
            calculation_method=calculation_method,
            update_data=update_data,
            threading=threading,
            output_component_types=output_component_types,
            continue_on_batch_error=continue_on_batch_error,
            decode_error=decode_error,
            tap_changing_strategy=tap_changing_strategy,
            calculation_initialization=calculation_initialization,
            batch_initialization=batch_initialization,
            get_model_state=get_model_state,
            experimental_features=experimental_features,
        )

    @overload
    def calculate_state_estimation(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: set[ComponentTypeVar] | list[ComponentTypeVar] | None = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
    ) -> SingleRowBasedOutputDataset: ...
    @overload
    def calculate_state_estimation(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeFilterOptions = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
    ) -> SingleColumnarOutputDataset: ...
    @overload
    def calculate_state_estimation(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeMappingDict = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
    ) -> SingleOutputDataset: ...
    @overload
    def calculate_state_estimation(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: set[ComponentTypeVar] | list[ComponentTypeVar] | None = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
    ) -> DenseBatchRowBasedOutputDataset: ...
    @overload
    def calculate_state_estimation(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeFilterOptions = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
    ) -> DenseBatchColumnarOutputDataset: ...
    @overload
    def calculate_state_estimation(
        self,
        *,
        symmetric: bool = ...,
        error_tolerance: float = ...,
        max_iterations: int = ...,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeMappingDict = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
    ) -> DenseBatchOutputDataset: ...
    def calculate_state_estimation(  # noqa: PLR0913
        self,
        *,
        symmetric: bool = True,
        error_tolerance: float = 1e-8,
        max_iterations: int = 20,
        calculation_method: CalculationMethod | str = CalculationMethod.iterative_linear,
        update_data: BatchDatasetLike | list[BatchDatasetLike] | None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
    ) -> Dataset:
        """
        Calculate state estimation once with the current model attributes.
        Or calculate in batch with the given update dataset in batch.

        Args:
            symmetric (bool, optional): Whether to perform a three-phase symmetric calculation.

                - True: Three-phase symmetric calculation, even for asymmetric loads/generations (Default).
                - False: Three-phase asymmetric calculation.
            error_tolerance (float, optional): error tolerance for voltage in p.u., only applicable when the
                calculation method is iterative.
            max_iterations (int, optional): Maximum number of iterations, applicable only when the calculation method
                is iterative.
            calculation_method (an enumeration): Use iterative linear method.
            update_data (dict, optional):
                None: Calculate state estimation once with the current model attributes.

                Or a dictionary for batch calculation with batch update.

                    - key: Component type name to be updated in batch.
                    - value:

                        - For dense (uniform) update batch (a 2D numpy structured array):

                            - Dimension 0: Each batch.
                            - Dimension 1: Each updated element per batch for this component type.
                        - For sparse (non-uniform) update batch (a dictionary containing two keys)::

                            - indptr: A 1D numpy int64 array with length n_batch + 1. Given batch number k, the
                              update array for this batch is data[indptr[k]:indptr[k + 1]]. This is the concept of
                              compressed sparse structure.
                              https://docs.scipy.org/doc/scipy/reference/generated/scipy.sparse.csr_matrix.html
                            - data: 1D numpy structured array in flat.
                Or a list of such dictionaries (batch datasets) to represent multiple dimensions of cartesian product.
                The calculation core will interpret these datasets as a cartesian product of all the scenarios.
                Each batch dataset in the list represents one dimension of the cartesian product.
                The output will then have row size equal to the product of the batch sizes of all these datasets,
                in 1D flat structure.
                E.g., if you have three batch datasets with batch sizes 2, 3, and 4 respectively,
                and the number of nodes is 5, the final output for nodes will have shape (2*3*4, 5).
            threading (int, optional): Applicable only for batch calculation.

                - < 0: Sequential
                - = 0: Parallel, use number of hardware threads
                - > 0: Specify number of parallel threads
            output_component_types (ComponentAttributeMapping):

                - None: Row based data for all component types.
                - set[ComponentTypeVar] or list[ComponentTypeVar]: Row based data for the specified component types.
                - ComponentAttributeFilterOptions: Columnar data for all component types.
                - ComponentAttributeMappingDict:
                    key: ComponentType
                    value:
                        - None: Row based data for the specified component types.
                        - ComponentAttributeFilterOptions: Columnar data for the specified component types.
                        - set[str] | list[str]: Columnar data for the specified component types and attributes.
            continue_on_batch_error (bool, optional):
                Continue the program (instead of throwing error) if some scenarios fail.
                You can still retrieve the errors and succeeded/failed scenarios via the batch_error.

                **WARNING:** The output is unspecified for failing scenarios.
            decode_error (bool, optional):
                Decode error messages to their derived types if possible.

        Returns:
            Dictionary of results of all components.

                - key: Component type name to be updated in batch.
                - value:

                    - For single calculation: 1D numpy structured array for the results of this component type.
                    - For batch calculation: 2D numpy structured array for the results of this component type.

                        - Dimension 0: Each batch.
                        - Dimension 1: The result of each element for this component type.

            **WARNING:** The output is unspecified for failing scenarios when continue_on_batch_error.

        Raises:
            Exception: In case an error in the core occurs and not continue_on_batch_error, an exception will be thrown.
        """
        return self._calculate_state_estimation(
            symmetric=symmetric,
            error_tolerance=error_tolerance,
            max_iterations=max_iterations,
            calculation_method=calculation_method,
            update_data=update_data,
            threading=threading,
            output_component_types=output_component_types,
            continue_on_batch_error=continue_on_batch_error,
            decode_error=decode_error,
        )

    @overload
    def calculate_short_circuit(
        self,
        *,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: set[ComponentTypeVar] | list[ComponentTypeVar] | None = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ...,
    ) -> SingleRowBasedResult: ...
    @overload
    def calculate_short_circuit(
        self,
        *,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeFilterOptions = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ...,
    ) -> SingleColumnarOutputDataset: ...
    @overload
    def calculate_short_circuit(
        self,
        *,
        calculation_method: CalculationMethod | str = ...,
        update_data: None = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeMappingDict = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ...,
    ) -> SingleOutputDataset: ...
    @overload
    def calculate_short_circuit(
        self,
        *,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: set[ComponentTypeVar] | list[ComponentTypeVar] | None = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ...,
    ) -> DenseBatchRowBasedOutputDataset: ...
    @overload
    def calculate_short_circuit(
        self,
        *,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeFilterOptions = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ...,
    ) -> DenseBatchColumnarOutputDataset: ...
    @overload
    def calculate_short_circuit(
        self,
        *,
        calculation_method: CalculationMethod | str = ...,
        update_data: BatchDatasetLike | list[BatchDatasetLike] = ...,
        threading: int = ...,
        output_component_types: ComponentAttributeMappingDict = ...,
        continue_on_batch_error: bool = ...,
        decode_error: bool = ...,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ...,
    ) -> DenseBatchOutputDataset: ...
    def calculate_short_circuit(  # noqa: PLR0913
        self,
        *,
        calculation_method: CalculationMethod | str = CalculationMethod.iec60909,
        update_data: BatchDatasetLike | list[BatchDatasetLike] | None = None,
        threading: int = -1,
        output_component_types: ComponentAttributeMapping = None,
        continue_on_batch_error: bool = False,
        decode_error: bool = True,
        short_circuit_voltage_scaling: ShortCircuitVoltageScaling | str = ShortCircuitVoltageScaling.maximum,
    ) -> Dataset:
        """
        Calculate a short circuit once with the current model attributes.
        Or calculate in batch with the given update dataset in batch

        Args:
            calculation_method (an enumeration): Use the iec60909 standard.
            update_data:
                None: calculate a short circuit once with the current model attributes.

                Or a dictionary for batch calculation with batch update

                    - key: Component type name to be updated in batch
                    - value:

                        - For dense (uniform) update batch (a 2D numpy structured array):

                            - Dimension 0: each batch
                            - Dimension 1: each updated element per batch for this component type
                        - For sparse (non-uniform) update batch (a dictionary containing two keys)::

                            - indptr: A 1D numpy int64 array with length n_batch + 1. Given batch number k, the
                              update array for this batch is data[indptr[k]:indptr[k + 1]]. This is the concept of
                              compressed sparse structure.
                              https://docs.scipy.org/doc/scipy/reference/generated/scipy.sparse.csr_matrix.html
                            - data: 1D numpy structured array in flat.
                Or a list of such dictionaries (batch datasets) to represent multiple dimensions of cartesian product.
                The calculation core will interpret these datasets as a cartesian product of all the scenarios.
                Each batch dataset in the list represents one dimension of the cartesian product.
                The output will then have row size equal to the product of the batch sizes of all these datasets,
                in 1D flat structure.
                E.g., if you have three batch datasets with batch sizes 2, 3, and 4 respectively,
                and the number of nodes is 5, the final output for nodes will have shape (2*3*4, 5).
            threading (int, optional): Applicable only for batch calculation.

                - < 0: Sequential
                - = 0: Parallel, use number of hardware threads
                - > 0: Specify number of parallel threads
            output_component_types (ComponentAttributeMapping):

                - None: Row based data for all component types.
                - set[ComponentTypeVar] or list[ComponentTypeVar]: Row based data for the specified component types.
                - ComponentAttributeFilterOptions: Columnar data for all component types.
                - ComponentAttributeMappingDict:
                    key: ComponentType
                    value:
                        - None: Row based data for the specified component types.
                        - ComponentAttributeFilterOptions: Columnar data for the specified component types.
                        - set[str] | list[str]: Columnar data for the specified component types and attributes.
            continue_on_batch_error (bool, optional):
                Continue the program (instead of throwing error) if some scenarios fail.
                You can still retrieve the errors and succeeded/failed scenarios via the batch_error.

                **WARNING:** The output is unspecified for failing scenarios.
            decode_error (bool, optional):
                Decode error messages to their derived types if possible.
            short_circuit_voltage_scaling ({ShortCircuitVoltageSaling, str}, optional):
                Whether to use the maximum or minimum voltage scaling.
                By default, the maximum voltage scaling is used to calculate the short circuit.

        Returns:
            Dictionary of results of all components.

                - key: Component type name to be updated in batch.
                - value:

                    - For single calculation: 1D numpy structured array for the results of this component type.
                    - For batch calculation: 2D numpy structured array for the results of this component type.

                        - Dimension 0: Each batch.
                        - Dimension 1: The result of each element for this component type.

            **WARNING:** The output is unspecified for failing scenarios when continue_on_batch_error.

        Raises:
            Exception: In case an error in the core occurs and not continue_on_batch_error, an exception will be thrown.
        """
        return self._calculate_short_circuit(
            calculation_method=calculation_method,
            update_data=update_data,
            threading=threading,
            output_component_types=output_component_types,
            continue_on_batch_error=continue_on_batch_error,
            decode_error=decode_error,
            short_circuit_voltage_scaling=short_circuit_voltage_scaling,
        )

    def __del__(self):
        get_pgc().destroy_model(self._model_ptr)
