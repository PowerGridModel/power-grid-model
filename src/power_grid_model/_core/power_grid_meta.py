# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

"""
Load meta data from C core and define numpy structured array
"""

from dataclasses import dataclass
from enum import IntEnum
from typing import Any, overload

import numpy as np

from power_grid_model._core._v2_compatibility import (
    deprecate_dataset_component,
    deprecate_positional_arguments as _deprecate_positional_arguments,
)
from power_grid_model._core.data_types import DenseBatchArray, SingleArray
from power_grid_model._core.dataset_definitions import (
    AttributeType,
    AttributeTypeLike,
    ComponentTypeLike,
    ComponentTypeVar,
    DatasetType,
    DatasetTypeLike,
    _str_to_attribute_type,
    _str_to_component_type,
    _str_to_datatype,
)
from power_grid_model._core.power_grid_core import (
    AttributePtr,
    ComponentPtr,
    DatasetPtr,
    get_power_grid_core as get_pgc,
)


# constant enum for ctype
class PGMCType(IntEnum):
    """enumeration for ctype"""

    int32 = 0
    int8 = 1
    double = 2
    double3 = 3


_CTYPE_NUMPY_MAP = {PGMCType.double: "f8", PGMCType.int32: "i4", PGMCType.int8: "i1", PGMCType.double3: "(3,)f8"}
_ENDIANNESS = "<" if get_pgc().is_little_endian() == 1 else ">"
_NAN_VALUE_MAP = {
    f"{_ENDIANNESS}f8": np.nan,
    f"{_ENDIANNESS}(3,)f8": np.nan,
    f"{_ENDIANNESS}i4": np.iinfo(f"{_ENDIANNESS}i4").min,
    f"{_ENDIANNESS}i1": np.iinfo(f"{_ENDIANNESS}i1").min,
}


@dataclass
class ComponentMetaData:
    """
    Data class for component metadata
    """

    dtype: np.dtype
    dtype_dict: dict[AttributeTypeLike, Any]
    nans: dict[AttributeTypeLike, float | int]
    nan_scalar: np.ndarray

    def __getitem__(self, item):
        """
        Get item of dataclass

        Args:
            item: item name

        Returns:

        """
        return getattr(self, item)


DatasetMetaData = dict[ComponentTypeVar, ComponentMetaData]
PowerGridMetaData = dict[DatasetType, DatasetMetaData]
"""
The data types for all dataset types and components used by the Power Grid Model.
"""


class _DatasetMetaData(dict):
    """Public dataset meta data that warns when a deprecated component is accessed by key."""

    # TODO(mgovers): v2: remove this class

    def __init__(self, dataset_type: DatasetType, data: DatasetMetaData):
        super().__init__(data)
        self.dataset_type = dataset_type

    def __getitem__(self, key):
        deprecate_dataset_component(self.dataset_type, key, stacklevel=3)
        return super().__getitem__(key)

    def get(self, key, default=None):
        deprecate_dataset_component(self.dataset_type, key, stacklevel=3)
        return super().get(key, default)


def _generate_meta_data() -> PowerGridMetaData:
    """

    Returns: meta data for all dataset

    """
    py_meta_data = {}
    n_datasets = get_pgc().meta_n_datasets()
    for i in range(n_datasets):
        dataset = get_pgc().meta_get_dataset_by_idx(i)
        py_meta_data[_str_to_datatype(get_pgc().meta_dataset_name(dataset))] = _generate_meta_dataset(dataset)
    return py_meta_data


def _generate_meta_dataset(dataset: DatasetPtr) -> DatasetMetaData:
    """

    Args:
        dataset: dataset

    Returns: meta data for one dataset

    """
    py_meta_dataset = {}
    n_components = get_pgc().meta_n_components(dataset)
    for i in range(n_components):
        component = get_pgc().meta_get_component_by_idx(dataset, i)
        py_meta_dataset[_str_to_component_type(get_pgc().meta_component_name(component))] = _generate_meta_component(
            component
        )
    return py_meta_dataset


def _generate_meta_component(component: ComponentPtr) -> ComponentMetaData:
    """

    Args:
        component: component

    Returns: meta data for one component

    """

    dtype_dict = _generate_meta_attributes(component)
    dtype = np.dtype({k: v for k, v in dtype_dict.items() if k != "nans"})  # type: ignore
    nans = dict(zip(dtype_dict["names"], dtype_dict["nans"]))
    if dtype.alignment != get_pgc().meta_component_alignment(component):
        raise TypeError(f'Aligment mismatch for component type: "{get_pgc().meta_component_name(component)}" !')
    # get single nan scalar
    nan_scalar = np.empty(1, dtype=dtype)
    for key, value in nans.items():
        nan_scalar[key] = value
    return ComponentMetaData(dtype=dtype, dtype_dict=dtype_dict, nans=nans, nan_scalar=nan_scalar)


def _generate_meta_attributes(component: ComponentPtr) -> dict:
    """

    Args:
        component: component

    Returns: meta data for all attributes

    """
    names = []
    formats = []
    offsets = []
    nans = []
    n_attrs = get_pgc().meta_n_attributes(component)
    for i in range(n_attrs):
        attribute: AttributePtr = get_pgc().meta_get_attribute_by_idx(component, i)
        attr_name: AttributeType = _str_to_attribute_type(get_pgc().meta_attribute_name(attribute))
        attr_ctype: int = get_pgc().meta_attribute_ctype(attribute)
        attr_offset: int = get_pgc().meta_attribute_offset(attribute)
        attr_np_type = f"{_ENDIANNESS}{_CTYPE_NUMPY_MAP[PGMCType(attr_ctype)]}"
        attr_nan = _NAN_VALUE_MAP[attr_np_type]
        names.append(attr_name)
        formats.append(attr_np_type)
        offsets.append(attr_offset)
        nans.append(attr_nan)
    return {
        "names": names,
        "formats": formats,
        "offsets": offsets,
        "itemsize": get_pgc().meta_component_size(component),
        "aligned": True,
        "nans": nans,
    }


# store meta data; internal code uses the non-warning _power_grid_meta_data
_power_grid_meta_data = _generate_meta_data()
# TODO(mgovers): v2: power_grid_meta_data = _power_grid_meta_data
power_grid_meta_data: PowerGridMetaData = {
    dataset_type: _DatasetMetaData(dataset_type, dataset_meta)
    for dataset_type, dataset_meta in _power_grid_meta_data.items()
}
"""
The data types for all dataset types and components used by the Power Grid Model.
"""


def _component_meta_data(data_type: DatasetTypeLike, component_type: ComponentTypeLike) -> ComponentMetaData:
    data_type = _str_to_datatype(data_type)
    component_type = _str_to_component_type(component_type)
    # stacklevel points at the user's call to the decorated public function
    deprecate_dataset_component(data_type, component_type, stacklevel=5)
    return _power_grid_meta_data[data_type][component_type]


@overload
def initialize_array(
    data_type: DatasetTypeLike,
    component_type: ComponentTypeLike,
    shape: int | tuple[int],
    *,
    empty: bool = False,
) -> SingleArray: ...
@overload
def initialize_array(
    data_type: DatasetTypeLike,
    component_type: ComponentTypeLike,
    shape: tuple[int, int],
    *,
    empty: bool = False,
) -> DenseBatchArray: ...
@overload  # TODO(mgovers): v2: remove this legacy overload
def initialize_array(
    data_type: DatasetTypeLike,
    component_type: ComponentTypeLike,
    shape: int | tuple[int],
    empty: bool,
) -> SingleArray: ...
@overload  # TODO(mgovers): v2: remove this legacy overload
def initialize_array(
    data_type: DatasetTypeLike,
    component_type: ComponentTypeLike,
    shape: tuple[int, int],
    empty: bool,
) -> DenseBatchArray: ...
@_deprecate_positional_arguments  # TODO(mgovers): v2: remove this compatibility
def initialize_array(
    data_type: DatasetTypeLike,
    component_type: ComponentTypeLike,
    shape: int | tuple[int] | tuple[int, int],
    *,
    empty: bool = False,
) -> SingleArray | DenseBatchArray:
    """
    Initializes an array for use in Power Grid Model calculations

    Args:
        data_type: input, update, sym_output, or asym_output
        component_type: one component type, e.g. node
        shape: shape of initialization
            integer, it is a 1-dimensional array
            tuple, it is an N-dimensional (tuple.shape) array
        empty: if True, leave the memory block un-initialized

    Returns:
        np structured array with all entries as null value
    """
    component_meta_data = _component_meta_data(data_type, component_type)
    if not isinstance(shape, tuple):
        shape = (shape,)
    if empty:
        return np.empty(shape=shape, dtype=component_meta_data.dtype, order="C")
    return np.full(
        shape=shape,
        fill_value=component_meta_data.nan_scalar,
        dtype=component_meta_data.dtype,
        order="C",
    )


@overload  # TODO(mgovers): v2: make this the only remaining overload
def attribute_dtype(
    *, data_type: DatasetTypeLike, component_type: ComponentTypeLike, attribute: AttributeTypeLike
) -> np.dtype: ...
@overload  # TODO(mgovers): v2: remove this legacy overload
def attribute_dtype(
    data_type: DatasetTypeLike, component_type: ComponentTypeLike, attribute: AttributeTypeLike
) -> np.dtype: ...
@_deprecate_positional_arguments  # TODO(mgovers): v2: remove this compatibility
def attribute_dtype(
    *, data_type: DatasetTypeLike, component_type: ComponentTypeLike, attribute: AttributeTypeLike
) -> np.dtype:
    """Gives out dtype of the attribute to be used in a columnar data format

    Args:
        data_type (DatasetTypeLike): The type of dataset (input, update, sym_output, or asym_output)
        component_type (ComponentTypeLike): The type of component (e.g., node)
        attribute (AttributeTypeLike): The attribute whose dtype is required

    Returns:
        np.dtype: The dtype of the specified attribute
    """
    attribute = _str_to_attribute_type(attribute)
    return _component_meta_data(data_type, component_type).dtype[attribute]


@overload  # TODO(mgovers): v2: make this the only remaining overload
def attribute_empty_value(
    *, data_type: DatasetTypeLike, component_type: ComponentTypeLike, attribute: AttributeTypeLike
) -> np.ndarray: ...
@overload  # TODO(mgovers): v2: remove this legacy overload
def attribute_empty_value(
    data_type: DatasetTypeLike, component_type: ComponentTypeLike, attribute: AttributeTypeLike
) -> np.ndarray: ...
@_deprecate_positional_arguments  # TODO(mgovers): v2: remove this compatibility
def attribute_empty_value(
    *, data_type: DatasetTypeLike, component_type: ComponentTypeLike, attribute: AttributeTypeLike
) -> np.ndarray:
    """
    Returns the empty value for a specific attribute in the Power Grid Model.

    Args:
        data_type (DatasetTypeLike): The type of dataset (input, update, sym_output, or asym_output)
        component_type (ComponentTypeLike): The type of component (e.g., node)
        attribute (AttributeTypeLike): The attribute whose empty value is required

    Returns:
        np.ndarray: The empty value for the specified attribute
    """
    attribute = _str_to_attribute_type(attribute)
    return _component_meta_data(data_type, component_type).nan_scalar[attribute]
