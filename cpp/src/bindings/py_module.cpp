#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include "embedded_tables.hpp"
#include "libriichi/algo/agari.hpp"
#include "libriichi/algo/shanten.hpp"
#include "libriichi/ruleset.hpp"
#include "py_consts.hpp"
#include "py_mjai.hpp"
#include "py_state.hpp"
#include "py_stubs.hpp"

#include <cstdint>
#include <exception>
#include <span>
#include <stdexcept>

#ifndef LIBRIICHI_VERSION
#define LIBRIICHI_VERSION "0.1.0"
#endif

#ifndef LIBRIICHI_PROFILE
#define LIBRIICHI_PROFILE "release"
#endif

namespace libriichi::py {
namespace {

bool decompress_embedded_table(
    PyObject* decompress_fn,
    std::span<const std::uint8_t> gz_bytes,
    PyObject*& out_bytes_obj) {
    PyObject* mv = PyMemoryView_FromMemory(
        const_cast<char*>(reinterpret_cast<const char*>(gz_bytes.data())),
        static_cast<Py_ssize_t>(gz_bytes.size()),
        PyBUF_READ);
    if (!mv) return false;

    PyObject* wbits = PyLong_FromLong(31);  // gzip header
    if (!wbits) {
        Py_DECREF(mv);
        return false;
    }
    out_bytes_obj = PyObject_CallFunctionObjArgs(decompress_fn, mv, wbits, nullptr);
    Py_DECREF(mv);
    Py_DECREF(wbits);
    return out_bytes_obj != nullptr;
}

bool init_lookup_tables() {
    if (algo::shanten::is_initialized() && algo::agari::is_initialized()) {
        return true;
    }

    PyObject* zlib_mod = PyImport_ImportModule("zlib");
    if (!zlib_mod) return false;
    PyObject* decompress_fn = PyObject_GetAttrString(zlib_mod, "decompress");
    Py_DECREF(zlib_mod);
    if (!decompress_fn) return false;

    PyObject* agari_obj = nullptr;
    PyObject* jihai_obj = nullptr;
    PyObject* suhai_obj = nullptr;

    const bool ok_decomp =
        decompress_embedded_table(decompress_fn, embedded::agari_gz(), agari_obj) &&
        decompress_embedded_table(decompress_fn, embedded::shanten_jihai_gz(), jihai_obj) &&
        decompress_embedded_table(decompress_fn, embedded::shanten_suhai_gz(), suhai_obj);
    Py_DECREF(decompress_fn);

    if (!ok_decomp) {
        Py_XDECREF(agari_obj);
        Py_XDECREF(jihai_obj);
        Py_XDECREF(suhai_obj);
        return false;
    }

    bool ok_init = true;
    try {
        auto as_span = [](PyObject* obj) -> std::span<const std::uint8_t> {
            char* buf = nullptr;
            Py_ssize_t len = 0;
            if (PyBytes_AsStringAndSize(obj, &buf, &len) < 0) {
                throw std::runtime_error("zlib.decompress did not return bytes");
            }
            return {reinterpret_cast<const std::uint8_t*>(buf), static_cast<std::size_t>(len)};
        };
        algo::shanten::init_tables(as_span(suhai_obj), as_span(jihai_obj));
        algo::agari::init_table(as_span(agari_obj));
    } catch (const std::exception& exc) {
        PyErr_SetString(PyExc_RuntimeError, exc.what());
        ok_init = false;
    }

    Py_DECREF(agari_obj);
    Py_DECREF(jihai_obj);
    Py_DECREF(suhai_obj);
    return ok_init;
}

template <typename Ruleset>
PyObject* create_flavor_namespace(const char* name) {
    static PyModuleDef four_def = {
        PyModuleDef_HEAD_INIT,
        "four",
        "Four-player Riichi engine.",
        -1,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
    };
    static PyModuleDef three_def = {
        PyModuleDef_HEAD_INIT,
        "three",
        "Three-player sanma Riichi engine.",
        -1,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
    };

    PyObject* ns = PyModule_Create(Ruleset::is_sanma ? &three_def : &four_def);
    if (!ns) return nullptr;

    auto attach = [&](const char* sub_name, PyObject* sub_mod) -> bool {
        if (!sub_mod) return false;
        if (PyModule_AddObject(ns, sub_name, sub_mod) < 0) {
            Py_DECREF(sub_mod);
            return false;
        }
        return true;
    };

    if (!attach("consts", ConstsModule<Ruleset>::create()) ||
        !attach("state", StateModule<Ruleset>::create()) ||
        !attach("mjai", MjaiModule<Ruleset>::create()) ||
        !attach("dataset", StubModules<Ruleset>::create_dataset()) ||
        !attach("arena", StubModules<Ruleset>::create_arena()) ||
        !attach("stat", StubModules<Ruleset>::create_stat())) {
        Py_DECREF(ns);
        return nullptr;
    }
    (void)name;
    return ns;
}

PyModuleDef g_core_module = {
    PyModuleDef_HEAD_INIT,
    "_core",
    "Unified C++20 Riichi Mahjong extension for 4-player and sanma.",
    -1,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
};

}  // namespace
}  // namespace libriichi::py

PyMODINIT_FUNC PyInit__core(void) {
    if (!libriichi::py::init_lookup_tables()) {
        return nullptr;
    }

    PyObject* m = PyModule_Create(&libriichi::py::g_core_module);
    if (!m) return nullptr;

    if (PyModule_AddStringConstant(m, "__version__", LIBRIICHI_VERSION) < 0 ||
        PyModule_AddStringConstant(m, "__profile__", LIBRIICHI_PROFILE) < 0) {
        Py_DECREF(m);
        return nullptr;
    }

    PyObject* four = libriichi::py::create_flavor_namespace<libriichi::FourPlayer>("four");
    if (!four || PyModule_AddObject(m, "four", four) < 0) {
        Py_XDECREF(four);
        Py_DECREF(m);
        return nullptr;
    }

    PyObject* three = libriichi::py::create_flavor_namespace<libriichi::ThreePlayer>("three");
    if (!three || PyModule_AddObject(m, "three", three) < 0) {
        Py_XDECREF(three);
        Py_DECREF(m);
        return nullptr;
    }

    return m;
}
