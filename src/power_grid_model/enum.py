# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

"""
Common enumerations used by the power-grid-model library.

Note: these enumeration match the C++ arithmetic core, so don't change the values unless you change them in C++ as well

"""

from power_grid_model._core.enum import (
    AngleMeasurementType,
    BatchInitialization,
    Branch3Side,
    BranchSide,
    CalculationInitialization,
    CalculationMethod,
    CalculationType,
    ComponentAttributeFilterOptions,
    ExperimentalFeatures,
    FaultPhase,
    FaultType,
    LoadGenType,
    LoggerType,
    MeasuredTerminalType,
    ShortCircuitVoltageScaling,
    TapChangingStrategy,
    WindingType,
    _ExperimentalFeatures,
)

__all__ = [
    "AngleMeasurementType",
    "BatchInitialization",
    "Branch3Side",
    "BranchSide",
    "CalculationInitialization",
    "CalculationMethod",
    "CalculationType",
    "ComponentAttributeFilterOptions",
    "ExperimentalFeatures",
    "FaultPhase",
    "FaultType",
    "LoadGenType",
    "LoggerType",
    "MeasuredTerminalType",
    "ShortCircuitVoltageScaling",
    "TapChangingStrategy",
    "WindingType",
    "_ExperimentalFeatures",
]
