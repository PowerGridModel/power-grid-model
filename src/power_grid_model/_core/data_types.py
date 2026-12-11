# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

"""
Data types involving PGM datasets.

Data types for library-internal use. In an attempt to clarify type hints, some types
have been defined and explained in this file.
"""

from collections.abc import Mapping
from typing import Any, NewType, TypedDict, TypeVar

import numpy as np

from power_grid_model._core.dataset_definitions import (
    AttributeType,  # noqa: F401
    AttributeTypeVar,
    ComponentType,
    ComponentTypeVar,
)

SingleArray = NewType("SingleArray", np.ndarray)

SingleColumn = NewType("SingleColumn", np.ndarray)
DenseBatchArray = NewType("DenseBatchArray", np.ndarray)

SingleColumnarData = dict[AttributeTypeVar, SingleColumn]

_SingleComponentData = TypeVar("_SingleComponentData", SingleArray, SingleColumnarData)  # deduction helper
SingleComponentData = SingleArray | SingleColumnarData

SingleRowBasedDataset = dict[ComponentTypeVar, SingleArray]
SingleColumnarDataset = dict[ComponentTypeVar, SingleColumnarData]
SingleDataset = dict[ComponentTypeVar, _SingleComponentData]

BatchList = list[SingleDataset]

BatchColumn = NewType("BatchColumn", np.ndarray)

DenseBatchColumnarData = dict[AttributeTypeVar, BatchColumn]

IndexPointer = NewType("IndexPointer", np.ndarray)


class SparseBatchColumnarData(TypedDict):
    """
    Sparse batch columnar data is a dictionary containing the keys `indptr` and `data`.

    - data: a :class:`SingleColumnarData`. The exact supported attribute columns depend on the component type.
    - indptr: an :class:`IndexPointer` representing the start and end indices for each batch scenario.

    - Examples:

        - structure: {"indptr": :class:`IndexPointer`, "data": :class:`SingleColumnarData`}
        - concrete example: {"indptr": [0, 2, 2, 3], "data": {"id": [0, 1, 0], "status": [1, 1, 0]}}

            - the scenario 0 sets the status of components with ids 0 and 1 to 1
              (and keeps defaults for other components)
            - scenario 1 keeps the default values for all components
            - scenario 2 sets the status of component with id 0 to 0 (and keeps defaults for other components)
    """

    indptr: IndexPointer
    data: SingleColumnarData


class SparseBatchArray(TypedDict):
    """
    A sparse batch array is a dictionary containing the keys `indptr` and `data`.

    - data: a :class:`SingleArray`. The exact dtype depends on the type of component.
    - indptr: an :class:`IndexPointer` representing the start and end indices for each batch scenario.

    - Examples:

        - structure: {"indptr": :class:`IndexPointer`, "data": :class:`SingleArray`}
        - concrete example: {"indptr": [0, 2, 2, 3], "data": [(0, 1, 1), (1, 1, 1), (0, 0, 0)]}

            - the scenario 0 sets the statuses of components with ids 0 and 1 to 1
              (and keeps defaults for other components)
            - scenario 1 keeps the default values for all components
            - scenario 2 sets the statuses of component with id 0 to 0 (and keeps defaults for other components)
    """

    indptr: IndexPointer
    data: SingleArray


SparseBatchData = SparseBatchArray | SparseBatchColumnarData

type SparseDataComponentType = str

BatchColumnarData = DenseBatchColumnarData | SparseBatchColumnarData

ColumnarData = SingleColumnarData | BatchColumnarData
BatchArray = DenseBatchArray | SparseBatchArray


BatchComponentData = BatchArray | BatchColumnarData


# Sparse input where indptr, data or both are unlabelled numpy arrays. TypedDict fields are invariant, so each
# mix of labelled and unlabelled fields needs its own variant; both labelled is SparseBatchArray or
# SparseBatchColumnarData itself.
class _SparseBatchArrayLike(TypedDict):
    """Sparse row based input with an unlabelled indptr and data."""

    indptr: np.ndarray
    data: np.ndarray


class _SparseBatchArrayUnlabelledIndptr(TypedDict):
    """Sparse row based input with an unlabelled indptr and labelled data."""

    indptr: np.ndarray
    data: SingleArray


class _SparseBatchArrayUnlabelledData(TypedDict):
    """Sparse row based input with a labelled indptr and unlabelled data."""

    indptr: IndexPointer
    data: np.ndarray


class _SparseBatchColumnarDataLike(TypedDict):
    """Sparse columnar input with an unlabelled indptr and unlabelled columns."""

    indptr: np.ndarray
    data: dict[Any, np.ndarray]


class _SparseBatchColumnarDataUnlabelledIndptr(TypedDict):
    """Sparse columnar input with an unlabelled indptr and labelled columns."""

    indptr: np.ndarray
    data: SingleColumnarData


class _SparseBatchColumnarDataUnlabelledData(TypedDict):
    """Sparse columnar input with a labelled indptr and unlabelled columns."""

    indptr: IndexPointer
    data: dict[Any, np.ndarray]


# Input-side counterparts of BatchComponentData and ComponentData for public functions: they also accept
# plain numpy data, so users are not required to label their arrays. Only dict containers are accepted,
# because the runtime checks (is_sparse, is_columnar) require a dict.
_UnlabelledComponentData = (
    np.ndarray
    | dict[Any, np.ndarray]
    | _SparseBatchArrayLike
    | _SparseBatchArrayUnlabelledIndptr
    | _SparseBatchArrayUnlabelledData
    | _SparseBatchColumnarDataLike
    | _SparseBatchColumnarDataUnlabelledIndptr
    | _SparseBatchColumnarDataUnlabelledData
)
BatchComponentDataLike = BatchComponentData | _UnlabelledComponentData

_BatchComponentData = TypeVar("_BatchComponentData", BatchArray, BatchColumnarData)  # deduction helper


BatchDataset = dict[ComponentTypeVar, _BatchComponentData]


DataArray = SingleArray | BatchArray


_ComponentData = TypeVar("_ComponentData", SingleComponentData, BatchComponentData)  # deduction helper
ComponentData = DataArray | ColumnarData
ComponentDataLike = ComponentData | _UnlabelledComponentData

# Input-side counterparts of the dataset types for public functions. Users pass plain numpy data, so the values are
# the *Like unions above. Mapping is covariant in its values, so dict[ComponentType, np.ndarray] matches; the keys are
# Any because they are converted to ComponentType on entry (_map_to_component_types), which is also where the data
# is cast to the internal types.
SingleComponentDataLike = SingleComponentData | np.ndarray | dict[Any, np.ndarray]
SingleDatasetLike = Mapping[Any, SingleComponentDataLike]
BatchDatasetLike = Mapping[Any, BatchComponentDataLike]
DatasetLike = Mapping[Any, ComponentDataLike]

Dataset = dict[ComponentTypeVar, _ComponentData]


DenseBatchData = DenseBatchArray | DenseBatchColumnarData

# Calculation results use plain numpy arrays, not the labelled types above: dict is invariant, so labelled values
# would break user code that annotates results with plain numpy arrays.
_OutputArray = np.ndarray
_ColumnarOutputData = dict[AttributeTypeVar, np.ndarray]

# overloads that only match on latest PGM type
SingleRowBasedResult = dict[ComponentTypeVar, _OutputArray]  # keeps the keys of SingleRowBasedDataset
SingleRowBasedOutputDataset = dict[ComponentType, _OutputArray]
SingleColumnarOutputDataset = dict[ComponentType, _ColumnarOutputData]
SingleOutputDataset = dict[ComponentType, _OutputArray | _ColumnarOutputData]
DenseBatchRowBasedOutputDataset = dict[ComponentType, _OutputArray]
DenseBatchColumnarOutputDataset = dict[ComponentType, _ColumnarOutputData]
DenseBatchOutputDataset = dict[ComponentType, _OutputArray | _ColumnarOutputData]
OutputDataset = dict[ComponentType, ComponentData]


NominalValue = int

RealValue = float

AsymValue = tuple[RealValue, RealValue, RealValue]

AttributeValue = RealValue | NominalValue | AsymValue

Component = dict[AttributeTypeVar, AttributeValue | str]

ComponentList = list[Component]

SinglePythonDataset = dict[ComponentTypeVar, ComponentList]

BatchPythonDataset = list[SinglePythonDataset]

PythonDataset = SinglePythonDataset | BatchPythonDataset
