#ifndef LIBRIICHI_BINDINGS_PY_CONSTS_HPP_
#define LIBRIICHI_BINDINGS_PY_CONSTS_HPP_

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <exception>

#include "libriichi/ruleset.hpp"

namespace libriichi::py {

template <typename Ruleset>
struct ConstsModule {
  static PyObject* py_obs_shape(PyObject* /*self*/, PyObject* arg) {
    const unsigned long ver_ul = PyLong_AsUnsignedLong(arg);
    if (ver_ul == static_cast<unsigned long>(-1) && PyErr_Occurred()) {
      return nullptr;
    }
    try {
      const auto [r, c] =
          Ruleset::obs_shape(static_cast<std::uint32_t>(ver_ul));
      return Py_BuildValue("(nn)", static_cast<Py_ssize_t>(r),
                           static_cast<Py_ssize_t>(c));
    } catch (const std::exception& exc) {
      PyErr_SetString(PyExc_ValueError, exc.what());
      return nullptr;
    }
  }

  static PyObject* py_oracle_obs_shape(PyObject* /*self*/, PyObject* arg) {
    const unsigned long ver_ul = PyLong_AsUnsignedLong(arg);
    if (ver_ul == static_cast<unsigned long>(-1) && PyErr_Occurred()) {
      return nullptr;
    }
    try {
      const auto [r, c] =
          Ruleset::oracle_obs_shape(static_cast<std::uint32_t>(ver_ul));
      return Py_BuildValue("(nn)", static_cast<Py_ssize_t>(r),
                           static_cast<Py_ssize_t>(c));
    } catch (const std::exception& exc) {
      PyErr_SetString(PyExc_ValueError, exc.what());
      return nullptr;
    }
  }

  static PyModuleDef* module_def() {
    static PyMethodDef methods[] = {
        {"obs_shape", py_obs_shape, METH_O,
         "Return observation tensor shape (channels, 34) for version."},
        {"oracle_obs_shape", py_oracle_obs_shape, METH_O,
         "Return oracle observation shape (channels, 34) for version."},
        {nullptr, nullptr, 0, nullptr},
    };
    static PyModuleDef def = {
        PyModuleDef_HEAD_INIT,
        "consts",
        "Constants and observation shapes.",
        -1,
        methods,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
    };
    return &def;
  }

  static PyObject* create() {
    PyObject* m = PyModule_Create(module_def());
    if (!m) return nullptr;

    if (PyModule_AddIntConstant(m, "MAX_VERSION",
                                static_cast<long>(Ruleset::kMaxVersion)) < 0 ||
        PyModule_AddIntConstant(m, "ACTION_SPACE",
                                static_cast<long>(Ruleset::kActionSpace)) < 0 ||
        PyModule_AddIntConstant(m, "GRP_SIZE",
                                static_cast<long>(Ruleset::kGrpSize)) < 0) {
      Py_DECREF(m);
      return nullptr;
    }
    if constexpr (Ruleset::kIsSanma) {
      if (PyModule_AddIntConstant(
              m, "NUM_PLAYERS", static_cast<long>(Ruleset::kNumPlayers)) < 0) {
        Py_DECREF(m);
        return nullptr;
      }
    }
    return m;
  }
};

}  // namespace libriichi::py

#endif  // LIBRIICHI_BINDINGS_PY_CONSTS_HPP_
