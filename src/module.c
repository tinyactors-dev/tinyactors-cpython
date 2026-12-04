/* The module tinyactors (PEP 489): its state per interpreter, its types
 * and functions. Everything a Host does is host.c and the files beside it. */
#include "extension.h"
#include "docs.h"

int ta_python_event_init_type(PyObject *module, ta_python_module_state *state);
int ta_python_view_init_type(PyObject *module, ta_python_module_state *state);

/* The MCP tool catalog of the core this module was built with
 * (tinyactors-core/mcp/tools.json, embedded by the build). */
static const char ta_python_mcp_catalog[] =
#include "mcp_tools.inc"
    ;

static PyObject *ta_python_mcp_tools(PyObject *module, PyObject *unused) {
    (void)module;
    (void)unused;
    return PyUnicode_FromString(ta_python_mcp_catalog);
}

static PyMethodDef ta_python_methods[] = {
    {"encode", ta_python_encode, METH_O, ta_python_doc_encode},
    {"decode", ta_python_decode, METH_O, ta_python_doc_decode},
    {"decode_traces", ta_python_decode_traces, METH_O, ta_python_doc_decode_traces},
    {"mcp_tools", ta_python_mcp_tools, METH_NOARGS, ta_python_doc_mcp_tools},
    {"read_snapshot", ta_python_read_snapshot, METH_O, ta_python_doc_read_snapshot},
    {"_binding_memory", ta_python_binding_memory, METH_O, ta_python_doc_binding_memory},
    {"compile_charts", (PyCFunction)(void (*)(void))ta_python_compile_charts, METH_FASTCALL | METH_KEYWORDS,
     ta_python_doc_compile_charts},
    {"compile_system", (PyCFunction)(void (*)(void))ta_python_compile_system, METH_FASTCALL | METH_KEYWORDS,
     ta_python_doc_compile_system},
    {NULL, NULL, 0, NULL}
};

/* Module methods can be called before an import loader executes Py_mod_exec. */
ta_python_module_state *ta_python_codec_state(PyObject *module) {
    ta_python_module_state *state = PyModule_GetState(module);
    if (state == NULL || state->address_type == NULL || state->undefined == NULL || state->support == NULL) {
        if (!PyErr_Occurred()) PyErr_SetString(PyExc_RuntimeError, "tinyactors is not initialized");
        return NULL;
    }
    return state;
}

struct PyModuleDef ta_python_module;

ta_python_module_state *ta_python_state_of_type(PyTypeObject *type) {
    PyObject *module = PyType_GetModuleByDef(type, &ta_python_module);
    return module ? ta_python_codec_state(module) : NULL;
}

#define TA_PYTHON_STATE_FIELDS(apply)                                                                           \
    apply(address_type) apply(undefined_type) apply(undefined) apply(host_type) apply(clock_type)                \
    apply(compiled_type) apply(snapshot_type) apply(chart_type) apply(send_type) apply(entry_type)               \
    apply(migrated_type) apply(invocation_type)                                                                \
    apply(event_type) apply(support) apply(error) apply(compile_error) apply(resolve_error) apply(diagnostic)    \
    apply(builtins) apply(attach) apply(settlers) apply(event_kinds) apply(event_key) apply(time_ns) apply(coroutine_function) \
    apply(actor_type) apply(host_config) apply(host_actors) apply(datamodels_of) apply(modules_of) apply(chart_refusal) apply(view_type)

static int ta_python_module_traverse(PyObject *module, visitproc visit, void *arg) {
    ta_python_module_state *state = PyModule_GetState(module);
    if (state == NULL) return 0;
#define TA_PYTHON_VISIT(field) Py_VISIT(state->field);
    TA_PYTHON_STATE_FIELDS(TA_PYTHON_VISIT)
#undef TA_PYTHON_VISIT
    return 0;
}

static int ta_python_module_clear(PyObject *module) {
    ta_python_module_state *state = PyModule_GetState(module);
    if (state == NULL) return 0;
#define TA_PYTHON_CLEAR(field) Py_CLEAR(state->field);
    TA_PYTHON_STATE_FIELDS(TA_PYTHON_CLEAR)
#undef TA_PYTHON_CLEAR
    return 0;
}

static void ta_python_module_free(void *module) {
    ta_python_module_clear((PyObject *)module);
}

#ifndef TA_PYTHON_VERSION
#error "TA_PYTHON_VERSION is the build's version (mise/cpython.rb, version_define)"
#endif

/* The types and objects, once per module instance. */
static int ta_python_module_exec(PyObject *module) {
    ta_python_module_state *state = PyModule_GetState(module);
    if (PyModule_AddStringConstant(module, "__version__", TA_PYTHON_VERSION) < 0 ||
        ta_python_value_types_init(module) < 0 || ta_python_support_init(module, state) < 0 ||
        ta_python_host_init_type(module, state) < 0 || ta_python_clock_init_type(module, state) < 0 ||
        ta_python_compile_init_type(module, state) < 0 || ta_python_snapshot_init_type(module, state) < 0 || ta_python_effects_init_types(module, state) < 0 ||
        ta_python_event_init_type(module, state) < 0 || ta_python_view_init_type(module, state) < 0)
        return -1;
    return 0;
}

static PyModuleDef_Slot ta_python_slots[] = {
    {Py_mod_exec, ta_python_module_exec},
    {Py_mod_multiple_interpreters, Py_MOD_MULTIPLE_INTERPRETERS_SUPPORTED},
    {Py_mod_gil, Py_MOD_GIL_NOT_USED},
    {0, NULL}
};

struct PyModuleDef ta_python_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "tinyactors",
    .m_doc = ta_python_doc_module,
    .m_size = sizeof(ta_python_module_state),
    .m_methods = ta_python_methods,
    .m_slots = ta_python_slots,
    .m_traverse = ta_python_module_traverse,
    .m_clear = ta_python_module_clear,
    .m_free = ta_python_module_free
};

/* CPython's import finds the module by this name (PEP 489). */
PyMODINIT_FUNC PyInit_tinyactors(void) {
    return PyModuleDef_Init(&ta_python_module);
}
