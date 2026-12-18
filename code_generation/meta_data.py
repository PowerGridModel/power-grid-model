# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

# define dataclass for meta data

from dataclasses import dataclass

from dataclasses_json import DataClassJsonMixin


@dataclass
class Attribute(DataClassJsonMixin):
    data_type: str
    names: str | list[str]
    description: str
    nan_value: str | None = None


@dataclass
class AttributeClass(DataClassJsonMixin):
    name: str
    attributes: list[Attribute]
    full_attributes: list[Attribute] | None = None
    base: str | None = None
    is_template: bool = False
    full_name: str | None = None
    specification_names: list[str] | None = None
    base_attributes: dict[str, list[Attribute]] | None = None


@dataclass
class DatasetMetaData(DataClassJsonMixin):
    name: str
    include_guard: str
    classes: list[AttributeClass]


@dataclass
class ObjectMapData(DataClassJsonMixin):
    names: list[str]
    class_name: str
    deprecated: bool = False  # TODO(mgovers): v2: remove deprecated components from the data instead


@dataclass
class DatasetMapData(DataClassJsonMixin):
    name: str
    is_template: bool
    components: list[ObjectMapData]


@dataclass
class AllDatasetMapData(DataClassJsonMixin):
    all_datasets: list[DatasetMapData]


@dataclass
class ErrorCodeData(DataClassJsonMixin):
    name: str
    index: int
    value: str  # hexadecimal literal, e.g. "0x00000105"
    description: str
    base_type: str | None = None
    user_type: str | None = None
    status: str | None = None
    public: bool = True  # if False, the C++ API exposes the error as its nearest public base type


@dataclass
class ExceptionMappingData(DataClassJsonMixin):
    exception: str
    error_code: str


@dataclass
class ErrorCodeMetaData(DataClassJsonMixin):
    error_code_level_n_bits: int
    error_code_max_bits: int
    error_codes: list[ErrorCodeData]
    exception_mappings: list[ExceptionMappingData]
