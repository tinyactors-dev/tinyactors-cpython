/* The "python" datamodel's expressions (AGENTS.md, "The "python"
 * datamodel"): the restrictive rewrite and the chart classes, in Python,
 * in support.py beside this file (the build writes it into support.inc as
 * a C string). The AST is not in the limited C API, so the rewrite walks
 * it with Python's own `ast` module, once per chart at chart_attach; an
 * evaluation is one call of a
 * compiled function of the session. In() is C, over the evaluation's
 * environment. */
#include "datamodel.h"
#include "../docs.h"

static const char ta_python_support_source[] =
#include "support.inc"
    ;

static PyObject *ta_python_support_get(PyObject *namespace, const char *name) {
    PyObject *value = NULL;
    if (PyDict_GetItemStringRef(namespace, name, &value) == 0)
        PyErr_Format(PyExc_RuntimeError, "support.py defines no %s", name);
    return value;
}

static PyObject *ta_python_attribute_of(const char *module, const char *name) {
    PyObject *imported = PyImport_ImportModule(module);
    if (!imported) return NULL;
    PyObject *value = PyObject_GetAttrString(imported, name);
    Py_DECREF(imported);
    return value;
}

/* Run support.py once for this module instance, and keep what C uses. */
int ta_python_support_init(PyObject *module, ta_python_module_state *state) {
    PyObject *namespace = PyDict_New(), *builtins = PyImport_ImportModule("builtins");
    PyObject *name = PyUnicode_FromString("tinyactors._support");
    int status = namespace && builtins && name && PyDict_SetItemString(namespace, "__builtins__", builtins) == 0 &&
                         PyDict_SetItemString(namespace, "__name__", name) == 0 &&
                         PyDict_SetItemString(namespace, "_tinyactors", module) == 0 /* Address, compile_charts */
                     ? 0
                     : -1;
    Py_XDECREF(name);
    PyObject *code = status == 0 ? Py_CompileString(ta_python_support_source, "tinyactors/support.py", Py_file_input) : NULL;
    PyObject *done = code ? PyEval_EvalCode(code, namespace, namespace) : NULL;
    Py_XDECREF(code);
    if (!done) status = -1;
    Py_XDECREF(done);
    if (status == 0) {
        state->support = Py_NewRef(namespace);
        state->error = ta_python_support_get(namespace, "TinyactorsError");
        state->compile_error = ta_python_support_get(namespace, "CompileError");
        state->resolve_error = ta_python_support_get(namespace, "ResolveError");
        state->diagnostic = ta_python_support_get(namespace, "Diagnostic");
        state->attach = ta_python_support_get(namespace, "attach");
        state->settlers = ta_python_support_get(namespace, "settlers");
        state->actor_type = ta_python_support_get(namespace, "Actor");
        state->host_config = ta_python_support_get(namespace, "host_config");
        state->host_actors = ta_python_support_get(namespace, "actors");
        state->datamodels_of = ta_python_support_get(namespace, "datamodels_of");
        state->modules_of = ta_python_support_get(namespace, "modules_of");
        state->chart_refusal = ta_python_support_get(namespace, "ChartRefusal");
        PyObject *names = ta_python_support_get(namespace, "BUILTINS");
        state->builtins = PyDict_New();
        for (Py_ssize_t i = 0; names && state->builtins && i < PyTuple_Size(names); i++) {
            PyObject *name = PyTuple_GetItem(names, i), *value = PyObject_GetAttr(builtins, name);
            if (!value || PyDict_SetItem(state->builtins, name, value) < 0) status = -1;
            Py_XDECREF(value);
        }
        Py_XDECREF(names);
        state->time_ns = ta_python_attribute_of("time", "time_ns");
        state->coroutine_function = ta_python_attribute_of("inspect", "iscoroutinefunction");
        state->event_kinds = Py_BuildValue("(sss)", "platform", "internal", "external");
        state->event_key = PyUnicode_InternFromString("_event");
        if (!state->error || !state->compile_error || !state->resolve_error || !state->diagnostic || !state->attach ||
            !state->settlers || !state->actor_type || !state->host_config || !state->host_actors || !state->datamodels_of || !state->modules_of || !state->chart_refusal || !names || !state->builtins || !state->time_ns || !state->coroutine_function ||
            !state->event_kinds || !state->event_key)
            status = -1;
        static const char *const exported[] = {"TinyactorsError", "StaleError", "StateError", "InvalidError",
                                               "UnsupportedError", "CompileError", "ResolveError", "Diagnostic", "Actor",
                                               "MemoryStore", "SQLiteStore", "Spawner", "compile_dir"};
        for (size_t i = 0; status == 0 && i < sizeof exported / sizeof exported[0]; i++) {
            PyObject *value = ta_python_support_get(namespace, exported[i]);
            if (!value || PyModule_AddObjectRef(module, exported[i], value) < 0) status = -1;
            Py_XDECREF(value);
        }
    }
    Py_XDECREF(namespace);
    Py_XDECREF(builtins);
    return status;
}

/* ---- In() ----------------------------------------------------------------------- */

/* In(state): the active state configuration of the evaluating session
 * (SCXML's In()), through the evaluation's environment. */
static PyObject *ta_python_in(PyObject *self, PyObject *name) {
    ta_python_datamodel *datamodel = PyCapsule_GetContext(self); /* NULL once the host is freed */
    if (!datamodel) {
        if (!PyErr_Occurred()) PyErr_SetString(PyExc_RuntimeError, "In() of a freed host");
        return NULL;
    }
    ta_datamodel_environment *environment = datamodel->environment;
    ta_string_view text;
    if (!PyUnicode_Check(name) || ta_python_text(name, &text) < 0) {
        if (!PyErr_Occurred()) PyErr_SetString(PyExc_TypeError, "In() takes a state's id, a str");
        return NULL;
    }
    if (!environment) {
        PyErr_SetString(PyExc_RuntimeError, "In() outside an evaluation");
        return NULL;
    }
    const ta_image *image = ta_datamodel_environment_image(environment);
    uint32_t state = ta_image_state_by_name(image, ta_datamodel_environment_chart(environment), text);
    return PyBool_FromLong(state != TA_NIL && ta_datamodel_environment_in(environment, state));
}

static PyMethodDef ta_python_in_def = {"In", ta_python_in, METH_O, ta_python_doc_in};

/* ---- host modules ------------------------------------------------------------------ */

/* A module function's first parameter: the session for the call. It reads
 * the session's variables and writes them (a copy each way, as values
 * cross between a chart and the application), offers In(), and refuses
 * _event and the system variables; once its call returns it refuses
 * everything (TA_ERROR_STALE). */
typedef struct ta_python_view {
    PyObject_HEAD
    PyObject *instance; /* the session's, NULL once the call returned */
    PyObject *in;       /* the host's In() */
    ta_python_module_state *state;
} ta_python_view;

/* A value crossing between a chart and a module: an Event shared (it is
 * immutable), any other value copied as for another actor. */
static PyObject *ta_python_crossing(ta_python_module_state *state, PyObject *value) {
    if (Py_IS_TYPE(value, (PyTypeObject *)state->event_type)) return Py_NewRef(value);
    return ta_python_value_copy(state, value);
}

/* The session's variable `name`, or NULL with AttributeError: a variable
 * the chart declares (its class's _ta_declared), nothing else. */
static int ta_python_view_declared(ta_python_view *view, PyObject *name) {
    if (!view->instance) {
        ta_python_raise_status(view->state, TA_ERROR_STALE); /* the call returned */
        return -1;
    }
    PyObject *declared = PyObject_GetAttrString((PyObject *)Py_TYPE(view->instance), "_ta_declared");
    int found = declared ? PySet_Contains(declared, name) : -1;
    Py_XDECREF(declared);
    if (found == 0)
        PyErr_Format(PyExc_AttributeError,
                     "the session has no variable %R: a module reads and writes the variables its chart declares, and "
                     "gets _event and the system variables as arguments",
                     name);
    return found == 1 ? 0 : -1;
}

static PyObject *ta_python_view_getattro(PyObject *self, PyObject *name) {
    ta_python_view *view = (ta_python_view *)self;
    if (PyUnicode_Check(name) && PyUnicode_CompareWithASCIIString(name, "In") == 0) {
        if (!view->instance) {
            ta_python_raise_status(view->state, TA_ERROR_STALE);
            return NULL;
        }
        return Py_NewRef(view->in);
    }
    if (ta_python_view_declared(view, name) < 0) return NULL;
    PyObject *value = PyObject_GetAttr(view->instance, name);
    PyObject *copy = value ? ta_python_crossing(view->state, value) : NULL;
    Py_XDECREF(value);
    return copy;
}

static int ta_python_view_setattro(PyObject *self, PyObject *name, PyObject *value) {
    ta_python_view *view = (ta_python_view *)self;
    if (ta_python_view_declared(view, name) < 0) return -1;
    if (!value) {
        PyErr_SetString(PyExc_AttributeError, "a session's variable is not deleted: assign None");
        return -1;
    }
    PyObject *copy = ta_python_crossing(view->state, value);
    int status = copy ? PyObject_SetAttr(view->instance, name, copy) : -1;
    Py_XDECREF(copy);
    return status;
}

static int ta_python_view_traverse(PyObject *self, visitproc visit, void *arg) {
    ta_python_view *view = (ta_python_view *)self;
    Py_VISIT(Py_TYPE(self));
    Py_VISIT(view->instance);
    Py_VISIT(view->in);
    return 0;
}

static int ta_python_view_clear(PyObject *self) {
    ta_python_view *view = (ta_python_view *)self;
    Py_CLEAR(view->instance);
    Py_CLEAR(view->in);
    return 0;
}

static void ta_python_view_dealloc(PyObject *self) {
    PyTypeObject *type = Py_TYPE(self);
    PyObject_GC_UnTrack(self);
    ta_python_view_clear(self);
    PyObject_GC_Del(self);
    Py_DECREF(type);
}

static PyType_Slot ta_python_view_slots[] = {
    {Py_tp_doc, (void *)ta_python_doc_session_view},
    {Py_tp_getattro, ta_python_view_getattro},
    {Py_tp_setattro, ta_python_view_setattro},
    {Py_tp_traverse, ta_python_view_traverse},
    {Py_tp_clear, ta_python_view_clear},
    {Py_tp_dealloc, ta_python_view_dealloc},
    {0, NULL}
};

static PyType_Spec ta_python_view_spec = {
    "tinyactors.SessionView", sizeof(ta_python_view), 0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_HAVE_GC | Py_TPFLAGS_IMMUTABLETYPE | Py_TPFLAGS_DISALLOW_INSTANTIATION,
    ta_python_view_slots
};

int ta_python_view_init_type(PyObject *module, ta_python_module_state *state) {
    state->view_type = PyType_FromModuleAndSpec(module, &ta_python_view_spec, NULL);
    return state->view_type ? 0 : -1;
}

/* The function and the arguments of a module call, read from _ta_call's
 * vector: a new reference to the function, or NULL with the call's error
 * (a module the host lacks, a function the module lacks). */
static PyObject *ta_python_module_function(ta_python_datamodel *datamodel, PyObject *module, PyObject *function) {
    PyObject *functions = NULL, *found = NULL;
    if (datamodel->modules && PyDict_GetItemRef(datamodel->modules, module, &functions) < 0) return NULL;
    if (!functions) {
        PyErr_Format(PyExc_LookupError, "the host has no module `%U`: give a host its modules with Host(..., modules={...})", module);
        return NULL;
    }
    if (PyDict_GetItemRef(functions, function, &found) == 0)
        PyErr_Format(PyExc_AttributeError, "the module `%U` has no function `%U`", module, function);
    Py_DECREF(functions);
    return found;
}

/* The chart's positional values of a module call: a view of _ta_call's
 * vector, for the call. */
typedef struct ta_python_values {
    PyObject *const *items;
    Py_ssize_t count;
} ta_python_values;

/* The arguments of a module call: the view first, then the chart's values,
 * copied. A new tuple, or NULL. */
static PyObject *ta_python_module_arguments(ta_python_module_state *state, PyObject *view, const ta_python_values *given) {
    PyObject *arguments = PyTuple_New(given->count + 1);
    if (!arguments) return NULL;
    PyTuple_SetItem(arguments, 0, Py_NewRef(view));
    for (Py_ssize_t i = 0; i < given->count; i++) {
        PyObject *copy = ta_python_crossing(state, given->items[i]);
        if (!copy) {
            Py_DECREF(arguments);
            return NULL;
        }
        PyTuple_SetItem(arguments, i + 1, copy);
    }
    return arguments;
}

/* _ta_call(session, module, function, *arguments, **named): what the
 * rewrite makes of pricing.total(order). The function runs with the
 * session's view first; every call into the host is refused meanwhile
 * (TA_ERROR_STATE); the view is stale once it returns; an awaitable it
 * returns is the evaluation's error. */
static PyObject *ta_python_module_call(PyObject *self, PyObject *const *given, Py_ssize_t count, PyObject *names) {
    ta_python_datamodel *datamodel = PyCapsule_GetContext(self); /* NULL once the host is freed */
    if (!datamodel) {
        if (!PyErr_Occurred()) PyErr_SetString(PyExc_RuntimeError, "a module call of a freed host");
        return NULL;
    }
    Py_ssize_t named = names ? PyTuple_Size(names) : 0, positional = PyVectorcall_NARGS((size_t)count);
    if (positional < 3) {
        PyErr_SetString(PyExc_TypeError, "_ta_call(session, module, function, ...)");
        return NULL;
    }
    ta_python_module_state *state = datamodel->state;
    PyObject *function = ta_python_module_function(datamodel, given[1], given[2]);
    if (!function) return NULL;
    ta_python_view *view = PyObject_GC_New(ta_python_view, (PyTypeObject *)state->view_type);
    if (!view) {
        Py_DECREF(function);
        return NULL;
    }
    view->instance = Py_NewRef(given[0]);
    view->in = NULL;
    view->state = state;
    PyDict_GetItemStringRef(datamodel->namespace, "In", &view->in);
    PyObject_GC_Track((PyObject *)view);
    PyObject *arguments = view->in ? ta_python_module_arguments(state, (PyObject *)view, &(ta_python_values){given + 3, positional - 3}) : NULL;
    PyObject *keywords = arguments && named ? PyDict_New() : NULL;
    int ready = arguments && (!named || keywords) ? 0 : -1;
    for (Py_ssize_t i = 0; ready == 0 && i < named; i++) {
        PyObject *copy = ta_python_crossing(state, given[positional + i]);
        if (!copy || PyDict_SetItem(keywords, PyTuple_GetItem(names, i), copy) < 0) ready = -1;
        Py_XDECREF(copy);
    }
    PyObject *result = NULL;
    if (ready == 0) {
        datamodel->host->calling++;
        result = PyObject_Call(function, arguments, keywords);
        datamodel->host->calling--;
    }
    Py_CLEAR(view->instance); /* stale from here */
    Py_DECREF(view);
    Py_XDECREF(arguments);
    Py_XDECREF(keywords);
    PyObject *copy = NULL;
    int awaitable = result ? PyObject_HasAttrStringWithError(result, "__await__") : 0;
    if (awaitable == 1) {
        PyObject *closed = PyObject_HasAttrStringWithError(result, "close") == 1 ? PyObject_CallMethod(result, "close", NULL) : NULL;
        Py_XDECREF(closed);
        PyErr_Clear(); /* the coroutine is never awaited: closed, not warned of */
        PyErr_Format(PyExc_TypeError, "%S.%S returned an awaitable: a module's functions return their value", given[1], given[2]);
    } else if (awaitable == 0 && result) {
        copy = ta_python_crossing(state, result);
    }
    Py_XDECREF(result);
    Py_DECREF(function);
    return copy;
}

static PyMethodDef ta_python_module_call_def = {"_ta_call", (PyCFunction)(void (*)(void))ta_python_module_call,
                                                METH_FASTCALL | METH_KEYWORDS, NULL};

/* The globals of a host's chart code: the allowed builtins and In().
 * In() reaches the datamodel through a capsule that holds no reference to
 * the Host, so a Host the application drops is freed at once, not at the
 * collector's next pass; ta_python_datamodel_free clears the capsule. */
int ta_python_namespace_init(ta_python_datamodel *datamodel) {
    datamodel->capsule = PyCapsule_New(datamodel, "tinyactors.datamodel", NULL);
    if (!datamodel->capsule || PyCapsule_SetContext(datamodel->capsule, datamodel) < 0) return -1;
    PyObject *in = PyCFunction_New(&ta_python_in_def, datamodel->capsule);
    PyObject *call = in ? PyCFunction_New(&ta_python_module_call_def, datamodel->capsule) : NULL;
    datamodel->namespace = call ? PyDict_New() : NULL;
    int status = datamodel->namespace && PyDict_SetItemString(datamodel->namespace, "__builtins__", datamodel->state->builtins) == 0 &&
                         PyDict_SetItemString(datamodel->namespace, "In", in) == 0 &&
                         PyDict_SetItemString(datamodel->namespace, "_ta_call", call) == 0
                     ? 0
                     : -1;
    Py_XDECREF(in);
    Py_XDECREF(call);
    return status;
}

/* ---- a chart ---------------------------------------------------------------------- */

static PyObject *ta_python_view_str(ta_string_view text) {
    return PyUnicode_DecodeUTF8(text.pointer ? text.pointer : "", text.length, "replace");
}

int ta_python_chart_compile(ta_python_datamodel *datamodel, const ta_python_attach *attach, ta_python_chart_row *row) {
    const ta_image *image = attach->image;
    uint32_t chart = attach->chart;
    uint32_t data_count = ta_image_data_count(image, chart), expression_count = ta_image_expression_count(image, chart);
    PyObject *data = PyTuple_New(data_count), *expressions = data ? PyList_New(0) : NULL;
    int status = expressions ? 0 : -1;
    for (uint32_t i = 0; status == 0 && i < data_count; i++) {
        ta_data_info info;
        PyObject *id = ta_image_data(image, (ta_chart_item){chart, i}, &info) == TA_OK ? ta_python_view_str(info.id) : NULL;
        if (!id) status = -1;
        else PyTuple_SetItem(data, i, id);
    }
    for (uint32_t i = 0; status == 0 && i < expression_count; i++) {
        ta_expression_info info;
        if (ta_image_expression(image, (ta_chart_item){chart, i}, &info) != TA_OK) {
            status = -1;
            break;
        }
        PyObject *source = ta_python_view_str(info.source);
        PyObject *entry = source ? Py_BuildValue("(IOI)", info.kind, source, info.line ? info.line : 1) : NULL;
        if (!entry || PyList_Append(expressions, entry) < 0) status = -1;
        Py_XDECREF(source);
        Py_XDECREF(entry);
    }
    PyObject *name = status == 0 ? ta_python_view_str(ta_image_chart_name(image, chart)) : NULL;
    PyObject *file = name ? ta_python_view_str(ta_image_chart_source(image, chart)) : NULL;
    PyObject *modules = datamodel->modules ? datamodel->modules : Py_None;
    PyObject *made = file ? PyObject_CallFunctionObjArgs(datamodel->state->attach, name, data, expressions,
                                                         datamodel->namespace, file, modules, NULL)
                          : NULL;
    Py_XDECREF(name);
    Py_XDECREF(file);
    Py_XDECREF(expressions);
    if (!made || !PyTuple_Check(made) || PyTuple_Size(made) != 4) {
        Py_XDECREF(made);
        Py_XDECREF(data);
        return -1;
    }
    row->chart = Py_NewRef(PyTuple_GetItem(made, 0));
    row->functions = Py_NewRef(PyTuple_GetItem(made, 1));
    row->data = Py_NewRef(PyTuple_GetItem(made, 3)); /* the <data> ids first, then what the chart declares */
    Py_DECREF(data);
    ta_image_info info;
    info.size = sizeof info;
    ta_image_get_info(image, &info);
    row->names = PyList_New(info.event_name_count);
    for (uint32_t i = 0; row->names && i < info.event_name_count; i++) PyList_SetItem(row->names, i, Py_NewRef(Py_None));
    row->invokeids = PyList_New(0); /* grown to a slot at its first event */
    row->origins = PyList_New(0);
    PyObject *reads = PyTuple_GetItem(made, 2);
    static const char *const names[] = {"_sessionid", "_name", "_ioprocessors"};
    for (uint32_t i = 0; i < 3; i++) {
        PyObject *key = PyUnicode_FromString(names[i]);
        if (key && PySet_Contains(reads, key) == 1) row->reads |= 1u << i;
        Py_XDECREF(key);
    }
    PyErr_Clear();
    Py_DECREF(made);
    return 0;
}
