# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

"""Core-backed input validation and validation-report conversion."""

import json
from collections.abc import Mapping
from typing import Any

from power_grid_model._core.dataset_definitions import (
    AttributeType as AT,
    ComponentType as CT,
    DatasetType,
    _map_to_component_types,
)
from power_grid_model._core.enum import _ExperimentalFeatures
from power_grid_model._core.error_handling import assert_no_error
from power_grid_model._core.options import Options
from power_grid_model._core.power_grid_core import (
    ConstDatasetPtr,
    ValidationReportPtr,
    get_power_grid_core as get_pgc,
)
from power_grid_model._core.power_grid_dataset import CConstDataset
from power_grid_model.data_types import BatchDataset, SingleDataset
from power_grid_model.enum import BranchSide, CalculationType, MeasuredTerminalType
from power_grid_model.validation.errors import (
    FaultPhaseError,
    InfinityError,
    InvalidAssociatedEnumValueError,
    InvalidEnumValueError,
    InvalidIdError,
    InvalidVoltageRegulationError,
    MissingValueError,
    MissingVoltageAngleMeasurementError,
    MixedCurrentAngleMeasurementTypeError,
    MixedPowerCurrentSensorError,
    MultiFieldValidationError,
    NotBetweenError,
    NotBetweenOrAtError,
    NotBooleanError,
    NotGreaterOrEqualError,
    NotGreaterThanError,
    NotLessOrEqualError,
    NotLessThanError,
    NotUniqueError,
    PQSigmaPairError,
    SameValueError,
    TransformerClockError,
    TwoValuesZeroError,
    UnsupportedMeasuredTerminalType,
    ValidationError,
)


def _cross_component_validation_issue_json_to_error(issue: Mapping[str, Any]) -> ValidationError:
    fields = [(CT(field["component"]), AT(field["field"])) for field in issue["fields"]]
    objects = [(CT(object_["component"]), object_["id"]) for object_ in issue["objects"]]
    match issue["rule"]:
        case "mixed_power_current_sensor":
            return MixedPowerCurrentSensorError(fields=fields, ids=objects)
        case "missing_voltage_angle_measurement":
            return MissingVoltageAngleMeasurementError(fields=fields, ids=objects)
        case _:
            raise ValueError(f"Unsupported cross-component validation rule '{issue['rule']}'.")


def _simple_validation_issue_json_to_error(  # noqa: PLR0911, PLR0912
    rule: str, component: CT, fields: list[AT], issue_ids: list[int], details: Mapping[str, Any]
) -> ValidationError:
    field = fields[0]
    match rule:
        case "missing_value":
            return MissingValueError(component, field, issue_ids)
        case "infinity":
            return InfinityError(component, field, issue_ids)
        case "not_less_than_zero":
            return NotLessThanError(component, field, issue_ids, 0)
        case "not_greater_than_zero":
            return NotGreaterThanError(component, field, issue_ids, 0)
        case "not_greater_or_equal":
            ref_value = details.get("ref_value")
            if ref_value is None:
                ref_value = f"{fields[1]}/{fields[-1]}" if fields[2:] else fields[1]
            return NotGreaterOrEqualError(component, field, issue_ids, ref_value)
        case "not_between":
            return NotBetweenError(component, field, issue_ids, (0, 1))
        case "not_less_than_one":
            return NotLessThanError(component, field, issue_ids, 1)
        case "not_less_than_or_equal_to":
            return NotLessOrEqualError(component, field, issue_ids, details.get("ref_value", 1e50))
        case "not_greater_than_or_equal_to_zero":
            return NotGreaterOrEqualError(component, field, issue_ids, 0)
        case "not_in_inclusive_range":
            ref_value = details.get(
                "ref_value", (-12, 12) if field in {AT.clock, AT.clock_12, AT.clock_13} else (AT.tap_min, AT.tap_max)
            )
            return NotBetweenOrAtError(component, field, issue_ids, ref_value)
        case "not_boolean":
            return NotBooleanError(component, field, issue_ids)
        case "not_unique":
            return NotUniqueError(component, field, issue_ids)
        case "not_valid_enum":
            enum_type = details.get("enum")
            if enum_type is None:
                raise ValueError("Invalid enum issue is missing enum metadata.")
            return InvalidEnumValueError(component, field, issue_ids, enum_type)
        case "invalid_id":
            return InvalidIdError(component, field, issue_ids, details.get("ref_components"), details.get("filters"))
        case "unsupported_measured_terminal_type":
            return UnsupportedMeasuredTerminalType(
                component,
                field,
                issue_ids,
                [
                    MeasuredTerminalType.branch_from,
                    MeasuredTerminalType.branch_to,
                    MeasuredTerminalType.branch3_1,
                    MeasuredTerminalType.branch3_2,
                    MeasuredTerminalType.branch3_3,
                ],
            )
        case _:
            raise ValueError(f"Unsupported validation rule '{rule}'.")


def _validation_issue_json_to_error(issue: Mapping[str, Any]) -> ValidationError:
    rule = issue["rule"]
    if "objects" in issue:
        return _cross_component_validation_issue_json_to_error(issue)

    component = CT(issue["component"])
    fields = [AT(field) for field in issue.get("fields", [])]
    if not fields:
        fields = [AT(issue["field"])]
    field = fields[0]
    issue_ids = issue["ids"]
    multi_field_error = {
        "same_value": SameValueError,
        "two_values_zero": TwoValuesZeroError,
        "multi_field_validation": MultiFieldValidationError,
        "pq_sigma_pair": PQSigmaPairError,
        "transformer_clock": TransformerClockError,
        "fault_phase": FaultPhaseError,
        "mixed_current_angle_measurement_type": MixedCurrentAngleMeasurementTypeError,
    }.get(rule)
    if multi_field_error is not None:
        return multi_field_error(component, fields, issue_ids)
    if rule == "invalid_voltage_regulation":
        return InvalidVoltageRegulationError(component, field, issue_ids)
    if rule == "invalid_associated_enum_value":
        return InvalidAssociatedEnumValueError(component, fields, issue_ids, BranchSide)
    return _simple_validation_issue_json_to_error(rule, component, fields, issue_ids, issue.get("details", {}))


def _make_validation_options(calculation_type: CalculationType, symmetric: bool) -> Options:
    options = Options()
    options.calculation_type = int(calculation_type)
    options.symmetric = int(symmetric)
    options.experimental_features = int(_ExperimentalFeatures.enabled)
    assert_no_error()
    return options


def _validate_input_data_core_single_type(
    input_data: SingleDataset,
    calculation_type: CalculationType,
    symmetric: bool = True,
) -> list[ValidationError] | None:
    input_data = _map_to_component_types(input_data)
    c_input_data = CConstDataset(input_data, DatasetType.input)
    options = _make_validation_options(calculation_type, symmetric)
    c_report: ValidationReportPtr | None = None
    try:
        c_report = get_pgc().create_validation_report()
        assert_no_error()
        get_pgc().validate_data(c_report, c_input_data.get_dataset_ptr(), ConstDatasetPtr(), options.opt)
        assert_no_error()
        report_data = get_pgc().validation_report_get_to_zero_terminated_string(c_report)
        assert_no_error()
        report = json.loads(report_data)
        errors = [_validation_issue_json_to_error(issue) for result in report["results"] for issue in result["issues"]]
        return errors or None
    finally:
        if c_report is not None and c_report.value is not None:
            get_pgc().destroy_validation_report(c_report)


def _validate_batch_data_core_single_type(
    input_data: SingleDataset,
    update_data: BatchDataset,
    calculation_type: CalculationType,
    symmetric: bool = True,
) -> dict[int, list[ValidationError]] | None:
    input_data = _map_to_component_types(input_data)
    update_data = _map_to_component_types(update_data)
    c_input_data = CConstDataset(input_data, DatasetType.input)
    c_update_data = CConstDataset(update_data, DatasetType.update)
    options = _make_validation_options(calculation_type, symmetric)
    c_report: ValidationReportPtr | None = None
    try:
        c_report = get_pgc().create_validation_report()
        assert_no_error()
        get_pgc().validate_data(c_report, c_input_data.get_dataset_ptr(), c_update_data.get_dataset_ptr(), options.opt)
        assert_no_error()
        report_data = get_pgc().validation_report_get_to_zero_terminated_string(c_report)
        assert_no_error()
        report = json.loads(report_data)
        errors: dict[int, list[ValidationError]] = {}
        for result in report["results"]:
            scenario = result["scenario"]
            if scenario is not None:
                scenario_errors = [_validation_issue_json_to_error(issue) for issue in result["issues"]]
                errors.setdefault(scenario, []).extend(scenario_errors)
        return errors or None
    finally:
        if c_report is not None and c_report.value is not None:
            get_pgc().destroy_validation_report(c_report)


def _validate_input_data_core(
    input_data: SingleDataset,
    calculation_type: CalculationType | None = None,
    symmetric: bool = True,
) -> list[ValidationError] | None:
    """Validate input data for all calculation types, removing duplicate errors."""
    if calculation_type is not None:
        return _validate_input_data_core_single_type(input_data, calculation_type, symmetric)

    errors: list[ValidationError] = []
    for calc_type in CalculationType:
        errors_calc_type = _validate_input_data_core_single_type(input_data, calc_type, symmetric)
        if errors_calc_type:
            errors.extend([e for e in errors_calc_type if e not in errors])
    return errors or None


def _validate_batch_data_core(
    input_data: SingleDataset,
    update_data: BatchDataset,
    calculation_type: CalculationType | None = None,
    symmetric: bool = True,
) -> dict[int, list[ValidationError]] | None:
    """Validate batch data for all calculation types, removing duplicate errors per scenario."""
    if calculation_type is not None:
        return _validate_batch_data_core_single_type(input_data, update_data, calculation_type, symmetric)

    errors: dict[int, list[ValidationError]] = {}
    for calc_type in CalculationType:
        errors_calc_type = _validate_batch_data_core_single_type(input_data, update_data, calc_type, symmetric)
        if errors_calc_type:
            for scenario, errors_specific_scenario in errors_calc_type.items():
                if scenario not in errors:
                    errors[scenario] = []
                errors[scenario].extend([e for e in errors_specific_scenario if e not in errors[scenario]])
    return errors or None


def _check_report(report: ValidationReportPtr) -> int:
    result = get_pgc().check_validation_report(report)
    assert_no_error()
    return result
