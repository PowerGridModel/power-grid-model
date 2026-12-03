# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

"""
Loader for the dynamic library
"""

import threading
from collections.abc import Callable
from ctypes import CDLL, CFUNCTYPE, POINTER, Structure, c_char, c_char_p, c_double, c_int8, c_size_t, c_void_p
from inspect import signature
from itertools import chain
from typing import Any

from power_grid_model._core.index_integer import IdC, IdxC
from power_grid_model._core.power_grid_model_c.get_pgm_dll_path import get_pgm_dll_path

# threading local
_thread_local_data = threading.local()


# integer index
IdxPtr = POINTER(IdxC)
"""Pointer to index."""
IdxDoublePtr = POINTER(IdxPtr)
"""Double pointer to index."""
IDPtr = POINTER(IdC)
"""Raw pointer to ids."""

# string data
CStr = c_char_p
"""Null terminated string."""
CStrPtr = POINTER(CStr)
"""Pointer to null terminated string."""
CharPtr = POINTER(c_char)
"""Raw pointer to char."""
CharDoublePtr = POINTER(CharPtr)
"""Double pointer to char."""

# callback type for PGM_logger_get_output
_LogOutputCallbackType = CFUNCTYPE(None, CharPtr, IdxC, c_void_p)
"""C callback: void(*)(char const* data, PGM_Idx size, void* user_data)"""

# raw data
VoidPtr = c_void_p
"""Raw void pointer."""
VoidDoublePtr = POINTER(c_void_p)
"""Double pointer to void."""

# functions with size_t return
_FUNC_SIZE_T_RES = {"meta_class_size", "meta_class_alignment", "meta_attribute_offset"}
_ARGS_TYPE_MAPPING = {bytes: CharPtr, str: CStr, int: IdxC, float: c_double}

# The c_void_p is extended only for type hinting and type checking; therefore no public methods are required.


class HandlePtr(c_void_p):
    """
    Pointer to handle
    """


class OptionsPtr(c_void_p):
    """
    Pointer to option
    """


class ValidationReportPtr(c_void_p):
    """
    Pointer to validation report
    """


class ModelPtr(c_void_p):
    """
    Pointer to model
    """


class DatasetPtr(c_void_p):
    """
    Pointer to dataset
    """


class ConstDatasetPtr(c_void_p):
    """
    Pointer to writable dataset
    """


class MutableDatasetPtr(c_void_p):
    """
    Pointer to writable dataset
    """


class WritableDatasetPtr(c_void_p):
    """
    Pointer to writable dataset
    """


class DatasetInfoPtr(c_void_p):
    """
    Pointer to dataset info
    """


class ComponentPtr(c_void_p):
    """
    Pointer to component
    """


class AttributePtr(c_void_p):
    """
    Pointer to attribute
    """


class DeserializerPtr(c_void_p):
    """
    Pointer to deserializer
    """


class SerializerPtr(c_void_p):
    """
    Pointer to serializer
    """


class LoggerPtr(c_void_p):
    """
    Pointer to logger
    """


class StateOutputPtr(c_void_p):
    """Pointer to owned native state output."""


class StateOutputRequestC(Structure):
    _fields_ = [("y_bus", IdxC), ("jacobian", IdxC), ("nodal_state", IdxC)]


class StateScenarioViewC(Structure):
    _fields_ = [
        ("has_state", IdxC),
        ("y_bus_requested", IdxC),
        ("jacobian_requested", IdxC),
        ("n_groups", IdxC),
        ("n_input_nodes", IdxC),
        ("input_node_group", IdxPtr),
        ("input_node_bus", IdxPtr),
        ("input_node_id", IDPtr),
        ("nodal_state_requested", IdxC),
    ]


DoublePtr = POINTER(c_double)
Int8Ptr = POINTER(c_int8)


class StateGroupViewC(Structure):
    _fields_ = [
        ("group", IdxC),
        ("n_bus", IdxC),
        ("is_symmetric", IdxC),
        ("n_user_node_refs", IdxC),
        ("bus_user_indptr", IdxPtr),
        ("bus_user_sequence", IdxPtr),
        ("bus_user_id", IDPtr),
        ("bus_kind", Int8Ptr),
        ("origin_branch3_id", IDPtr),
        ("has_y_bus", IdxC),
        ("y_bus_nnz", IdxC),
        ("y_bus_row_indptr", IdxPtr),
        ("y_bus_col_indices", IdxPtr),
        ("admittance_real", DoublePtr),
        ("admittance_imag", DoublePtr),
        ("n_admittance_values", IdxC),
        ("has_jacobians", IdxC),
        ("jacobian_nnz", IdxC),
        ("jacobian_row_indptr", IdxPtr),
        ("jacobian_col_indices", IdxPtr),
        ("n_jacobians", IdxC),
        ("n_nodal_states", IdxC),
    ]


class StateJacobianViewC(Structure):
    _fields_ = [
        ("iteration", IdxC),
        ("jacobian_h", DoublePtr),
        ("jacobian_n", DoublePtr),
        ("jacobian_m", DoublePtr),
        ("jacobian_l", DoublePtr),
        ("n_jacobian_values", IdxC),
    ]


class StateNodalStateViewC(Structure):
    _fields_ = [
        ("iteration", IdxC),
        ("voltage_magnitude", DoublePtr),
        ("voltage_angle", DoublePtr),
        ("n_voltage_values", IdxC),
    ]


StateOutputRequestPtr = POINTER(StateOutputRequestC)
StateScenarioViewPtr = POINTER(StateScenarioViewC)
StateGroupViewPtr = POINTER(StateGroupViewC)
StateJacobianViewPtr = POINTER(StateJacobianViewC)
StateNodalStateViewPtr = POINTER(StateNodalStateViewC)
StateOutputPtrPtr = POINTER(StateOutputPtr)


def _load_core() -> CDLL:
    """

    Returns: DLL/SO object

    """
    dll_path = get_pgm_dll_path()
    cdll = CDLL(str(dll_path))
    # assign return types
    # handle
    cdll.PGM_create_handle.argtypes = []
    cdll.PGM_create_handle.restype = HandlePtr
    cdll.PGM_destroy_handle.argtypes = [HandlePtr]
    cdll.PGM_destroy_handle.restype = None
    return cdll


# load dll once
_CDLL: CDLL = _load_core()

# manual argtypes for functions that use callback parameters (not handled by make_c_binding)
_CDLL.PGM_logger_get_output.argtypes = [HandlePtr, LoggerPtr, _LogOutputCallbackType, c_void_p]
_CDLL.PGM_logger_get_output.restype = None
_CDLL.PGM_calculate_with_state.argtypes = [
    HandlePtr,
    ModelPtr,
    OptionsPtr,
    MutableDatasetPtr,
    ConstDatasetPtr,
    StateOutputRequestPtr,
    IdxC,
    StateOutputPtrPtr,
]
_CDLL.PGM_calculate_with_state.restype = None


def make_c_binding(func: Callable):
    """
    Descriptor to make the function to bind to C

    Args:
        func: method object from PowerGridCore

    Returns:
        Binded function

    """
    name = func.__name__
    sig = signature(func)

    # get and convert types, skip first argument, as it is self
    py_argnames = list(sig.parameters.keys())[1:]
    py_argtypes = [v.annotation for v in sig.parameters.values()][1:]
    py_restype = sig.return_annotation
    c_argtypes = [_ARGS_TYPE_MAPPING.get(x, x) for x in py_argtypes]
    c_restype = _ARGS_TYPE_MAPPING.get(py_restype, py_restype)
    if c_restype == IdxC and name in _FUNC_SIZE_T_RES:
        c_restype = c_size_t
    # set argument in dll
    # mostly with handle pointer, except destroy function
    is_func_without_handle = ("destroy" in name) or ("version" in name)
    if is_func_without_handle:
        getattr(_CDLL, f"PGM_{name}").argtypes = c_argtypes
    else:
        getattr(_CDLL, f"PGM_{name}").argtypes = [HandlePtr, *c_argtypes]
    getattr(_CDLL, f"PGM_{name}").restype = c_restype

    # binding function
    def cbind_func(self, *args, **kwargs):
        c_inputs = [] if is_func_without_handle else [self._handle]
        args = chain(args, (kwargs[key] for key in py_argnames[len(args) :]))
        for arg in args:
            if isinstance(arg, str):
                c_inputs.append(arg.encode())
            else:
                c_inputs.append(arg)

        # call
        res = getattr(_CDLL, f"PGM_{name}")(*c_inputs)
        # convert to string for CStr
        if c_restype == CStr:
            res = res.decode() if res is not None else ""
        return res

    return cbind_func


class PowerGridCore:
    """
    DLL caller
    """

    _handle: HandlePtr

    # singleton of power grid core
    def __new__(cls, *args, **kwargs):
        instance = super().__new__(cls, *args, **kwargs)
        instance._handle = _CDLL.PGM_create_handle()
        return instance

    def __del__(self):
        _CDLL.PGM_destroy_handle(self._handle)

    # not copyable
    def __copy__(self):
        raise NotImplementedError("Class not copyable")

    def __deepcopy__(self, memodict):
        raise NotImplementedError("class not copyable")

    @make_c_binding
    def error_code(self) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def error_message(self) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def n_failed_scenarios(self) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def failed_scenarios(self) -> IdxPtr:  # type: ignore[empty-body, valid-type]
        pass  # pragma: no cover

    @make_c_binding
    def batch_error_codes(self) -> IdxPtr:  # type: ignore[empty-body, valid-type]
        pass  # pragma: no cover

    @make_c_binding
    def batch_errors(self) -> CStrPtr:  # type: ignore[empty-body, valid-type]
        pass  # pragma: no cover

    @make_c_binding
    def clear_error(self) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def version(self) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_n_datasets(self) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_get_dataset_by_idx(self, idx: int) -> DatasetPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_dataset_name(self, dataset: DatasetPtr) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_n_components(self, dataset: DatasetPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_get_component_by_idx(self, dataset: DatasetPtr, idx: int) -> ComponentPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_component_name(self, component: ComponentPtr) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_component_alignment(self, component: ComponentPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_component_size(self, component: ComponentPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_n_attributes(self, component: ComponentPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_get_attribute_by_idx(self, component: ComponentPtr, idx: int) -> AttributePtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_attribute_name(self, attribute: AttributePtr) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_attribute_ctype(self, attribute: AttributePtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def meta_attribute_offset(self, attribute: AttributePtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def is_little_endian(self) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def create_options(self) -> OptionsPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def destroy_options(self, opt: OptionsPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_calculation_type(self, opt: OptionsPtr, calculation_type: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_calculation_method(self, opt: OptionsPtr, method: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_tap_changing_strategy(self, opt: OptionsPtr, tap_changing_strategy: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_short_circuit_voltage_scaling(self, opt: OptionsPtr, short_circuit_voltage_scaling: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_calculation_initialization(self, opt: OptionsPtr, calculation_initialization: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_batch_initialization(self, opt: OptionsPtr, batch_initialization: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_experimental_features(self, opt: OptionsPtr, experimental_features: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_symmetric(self, opt: OptionsPtr, sym: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_err_tol(self, opt: OptionsPtr, err_tol: float) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_max_iter(self, opt: OptionsPtr, max_iter: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def set_threading(self, opt: OptionsPtr, threading: int) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def create_model(  # type: ignore[empty-body]
        self,
        system_frequency: float,
        input_data: ConstDatasetPtr,  # type: ignore[valid-type]
    ) -> ModelPtr:
        pass  # pragma: no cover

    @make_c_binding
    def update_model(  # type: ignore[empty-body]
        self,
        model: ModelPtr,
        update_data: ConstDatasetPtr,  # type: ignore[valid-type]
    ) -> None:
        pass  # pragma: no cover

    @make_c_binding
    def copy_model(self, model: ModelPtr) -> ModelPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def get_indexer(
        self,
        model: ModelPtr,
        component: str,
        size: int,
        ids: IDPtr,  # type: ignore[valid-type]
        indexer: IdxPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def destroy_model(self, model: ModelPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def calculate(  # type: ignore[empty-body]
        self,
        model: ModelPtr,
        opt: OptionsPtr,
        output_data: MutableDatasetPtr,  # type: ignore[valid-type]
        update_data: ConstDatasetPtr,  # type: ignore[valid-type]
    ) -> None:
        pass  # pragma: no cover

    @make_c_binding
    def calculate_with_state(  # noqa: PLR0913, PLR0917  # type: ignore[empty-body]
        self,
        model: ModelPtr,
        opt: OptionsPtr,
        output_data: MutableDatasetPtr,  # type: ignore[valid-type]
        update_data: ConstDatasetPtr,  # type: ignore[valid-type]
        requests: StateOutputRequestPtr,  # type: ignore[valid-type]
        request_count: int,
        state_output: StateOutputPtrPtr,  # type: ignore[valid-type]
    ) -> None:
        pass  # pragma: no cover

    @make_c_binding
    def state_output_scenario_count(self, state_output: StateOutputPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def state_output_get_scenario(
        self,
        state_output: StateOutputPtr,
        scenario_idx: int,
        view: StateScenarioViewPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def state_output_get_group(
        self,
        state_output: StateOutputPtr,
        scenario_idx: int,
        group_idx: int,
        view: StateGroupViewPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def state_output_jacobians_count(self, state_output: StateOutputPtr, scenario_idx: int, group_idx: int) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def state_output_get_jacobian(
        self,
        state_output: StateOutputPtr,
        scenario_idx: int,
        group_idx: int,
        jacobian_idx: int,
        view: StateJacobianViewPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def state_output_nodal_states_count(self, state_output: StateOutputPtr, scenario_idx: int, group_idx: int) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def state_output_get_nodal_state(
        self,
        state_output: StateOutputPtr,
        scenario_idx: int,
        group_idx: int,
        nodal_state_idx: int,
        view: StateNodalStateViewPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def destroy_state_output(self, state_output: StateOutputPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_name(self, info: DatasetInfoPtr) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_is_batch(self, info: DatasetInfoPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_batch_size(self, info: DatasetInfoPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_n_components(self, info: DatasetInfoPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_component_name(self, info: DatasetInfoPtr, component_idx: int) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_elements_per_scenario(  # type: ignore[empty-body]
        self, info: DatasetInfoPtr, component_idx: int
    ) -> int:
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_total_elements(self, info: DatasetInfoPtr, component_idx: int) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_has_attribute_indications(  # type: ignore[empty-body]
        self, info: DatasetInfoPtr, component_idx: int
    ) -> int:
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_n_attribute_indications(  # type: ignore[empty-body]
        self, info: DatasetInfoPtr, component_idx: int
    ) -> int:
        pass  # pragma: no cover

    @make_c_binding
    def dataset_info_attribute_name(  # type: ignore[empty-body]
        self, info: DatasetInfoPtr, component_idx: int, attribute_idx: int
    ) -> str:
        pass  # pragma: no cover

    @make_c_binding
    def create_dataset_mutable(  # type: ignore[empty-body]
        self, dataset: str, is_batch: int, batch_size: int
    ) -> MutableDatasetPtr:
        pass  # pragma: no cover

    @make_c_binding
    def destroy_dataset_mutable(self, dataset: MutableDatasetPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_mutable_add_buffer(  # type: ignore[empty-body]  # noqa: PLR0913,PLR0917
        self,
        dataset: MutableDatasetPtr,
        component: str,
        elements_per_scenario: int,
        total_elements: int,
        indptr: IdxPtr,  # type: ignore[valid-type]
        data: VoidPtr,  # type: ignore[valid-type]
    ) -> None:
        pass  # pragma: no cover

    @make_c_binding
    def dataset_mutable_add_attribute_buffer(
        self,
        dataset: MutableDatasetPtr,
        component: str,
        attribute: str,
        data: VoidPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_mutable_get_info(self, dataset: MutableDatasetPtr) -> DatasetInfoPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def create_dataset_const_from_mutable(  # type: ignore[empty-body]
        self, mutable_dataset: MutableDatasetPtr
    ) -> ConstDatasetPtr:
        pass  # pragma: no cover

    @make_c_binding
    def destroy_dataset_const(self, dataset: ConstDatasetPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_const_get_info(self, dataset: ConstDatasetPtr) -> DatasetInfoPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_const_set_next_cartesian_product_dimension(
        self, dataset: ConstDatasetPtr, next_dataset: ConstDatasetPtr
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_writable_get_info(self, dataset: WritableDatasetPtr) -> DatasetInfoPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_writable_set_buffer(
        self,
        dataset: WritableDatasetPtr,
        component: str,
        indptr: IdxPtr,  # type: ignore[valid-type]
        data: VoidPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def dataset_writable_set_attribute_buffer(
        self,
        dataset: WritableDatasetPtr,
        component: str,
        attribute: str,
        data: VoidPtr,  # type: ignore[valid-type]
    ) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def create_deserializer_from_binary_buffer(  # type: ignore[empty-body]
        self, data: bytes, size: int, serialization_format: int
    ) -> DeserializerPtr:
        pass  # pragma: no cover

    @make_c_binding
    def create_deserializer_from_null_terminated_string(  # type: ignore[empty-body]
        self, data: str, serialization_format: int
    ) -> DeserializerPtr:
        pass  # pragma: no cover

    @make_c_binding
    def deserializer_get_dataset(self, deserializer: DeserializerPtr) -> WritableDatasetPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def deserializer_parse_to_buffer(self, deserializer: DeserializerPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def destroy_deserializer(self, deserializer: DeserializerPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def create_serializer(  # type: ignore[empty-body]
        self, data: ConstDatasetPtr, serialization_format: int
    ) -> SerializerPtr:
        pass  # pragma: no cover

    @make_c_binding
    def serializer_get_to_binary_buffer(  # type: ignore[empty-body]
        self,
        serializer: SerializerPtr,
        use_compact_list: int,
        data: CharDoublePtr,  # type: ignore[valid-type]
        size: IdxPtr,  # type: ignore[valid-type]
    ) -> None:
        pass  # pragma: no cover

    @make_c_binding
    def serializer_get_to_zero_terminated_string(  # type: ignore[empty-body]
        self,
        serializer: SerializerPtr,
        use_compact_list: int,
        indent: int,
    ) -> str:
        pass  # pragma: no cover

    @make_c_binding
    def destroy_serializer(self, serializer: SerializerPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def create_logger(self, logger_type: int) -> LoggerPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def destroy_logger(self, logger: LoggerPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def register_logger(self, logger: LoggerPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def unregister_logger(self, logger: LoggerPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def unregister_all_loggers(self) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def logger_clear_content(self, logger: LoggerPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover

    def logger_get_output(self, logger: LoggerPtr) -> str:
        """Call PGM_logger_get_output and return the log content as a str."""
        result: list[str] = []

        @_LogOutputCallbackType
        def _cb(data: Any, size: int, _user_data: c_void_p) -> None:
            if size > 0:
                result.append(data[:size].decode())

        _CDLL.PGM_logger_get_output(self._handle, logger, _cb, None)
        return result[0] if result else ""

    def logger_get_output_lines(self, logger: LoggerPtr, line_callback: Callable[[str], None]) -> None:
        """Call PGM_logger_get_output and invoke line_callback for each non-empty line.

        Splits in bytes-space before decoding, so no intermediate full-content str is built.
        """

        @_LogOutputCallbackType
        def _cb(data: Any, size: int, _user_data: c_void_p) -> None:
            for line_bytes in data[:size].split(b"\n"):
                if line_bytes:
                    line_callback(line_bytes.decode())

        _CDLL.PGM_logger_get_output(self._handle, logger, _cb, None)

    @make_c_binding
    def create_validation_report(self) -> ValidationReportPtr:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def validate_data(  # type: ignore[empty-body]
        self,
        report: ValidationReportPtr,
        input_dataset: ConstDatasetPtr,
        update_dataset: ConstDatasetPtr,
        opt: OptionsPtr,
    ) -> None:
        pass  # pragma: no cover

    @make_c_binding
    def check_validation_report(self, report: ValidationReportPtr) -> int:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def validation_report_get_to_zero_terminated_string(self, report: ValidationReportPtr) -> str:  # type: ignore[empty-body]
        pass  # pragma: no cover

    @make_c_binding
    def destroy_validation_report(self, report: ValidationReportPtr) -> None:  # type: ignore[empty-body]
        pass  # pragma: no cover


# make one instance
def get_power_grid_core() -> PowerGridCore:
    try:
        return _thread_local_data.power_grid_core
    except AttributeError:
        _thread_local_data.power_grid_core = PowerGridCore()
        return _thread_local_data.power_grid_core


pgm_version = get_power_grid_core().version()
