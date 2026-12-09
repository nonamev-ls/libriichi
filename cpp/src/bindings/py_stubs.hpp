#ifndef LIBRIICHI_BINDINGS_PY_STUBS_HPP_
#define LIBRIICHI_BINDINGS_PY_STUBS_HPP_

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include "libriichi/ruleset.hpp"

namespace libriichi::py {

inline int stub_init_not_implemented(PyObject* /*self*/, PyObject* /*args*/,
                                     PyObject* /*kwds*/) {
  PyErr_SetString(PyExc_NotImplementedError,
                  "training/arena/stat modules are not included in this C++20 "
                  "inference-core build of libriichi");
  return -1;
}

template <typename Tag>
inline PyTypeObject& make_stub_type(const char* fqname) {
  static PyTypeObject type = [fqname]() {
    PyTypeObject t = {PyVarObject_HEAD_INIT(nullptr, 0)};
    t.tp_name = fqname;
    t.tp_basicsize = sizeof(PyObject);
    t.tp_flags = Py_TPFLAGS_DEFAULT;
    t.tp_init = stub_init_not_implemented;
    t.tp_new = PyType_GenericNew;
    return t;
  }();
  return type;
}

struct TagGameplay {};
struct TagGameplayLoader {};
struct TagGrp {};
struct TagOneVsThree {};
struct TagTwoVsTwo {};
struct TagOneVsTwo {};
struct TagThreeWay {};
struct TagStat {};

template <typename Ruleset>
struct StubModules {
  static bool add_stub_class(PyObject* mod, const char* name,
                             PyTypeObject& tp) {
    if (PyType_Ready(&tp) < 0) return false;
    Py_INCREF(&tp);
    if (PyModule_AddObject(mod, name, reinterpret_cast<PyObject*>(&tp)) < 0) {
      Py_DECREF(&tp);
      return false;
    }
    return true;
  }

  static PyObject* create_dataset() {
    static PyModuleDef def = {PyModuleDef_HEAD_INIT,
                              "dataset",
                              "Dataset module (stub).",
                              -1,
                              nullptr,
                              nullptr,
                              nullptr,
                              nullptr,
                              nullptr};
    PyObject* m = PyModule_Create(&def);
    if (!m) return nullptr;
    const bool ok =
        add_stub_class(
            m, "Gameplay",
            make_stub_type<TagGameplay>("libriichi.dataset.Gameplay")) &&
        add_stub_class(m, "GameplayLoader",
                       make_stub_type<TagGameplayLoader>(
                           "libriichi.dataset.GameplayLoader")) &&
        add_stub_class(m, "Grp",
                       make_stub_type<TagGrp>("libriichi.dataset.Grp"));
    if (!ok) {
      Py_DECREF(m);
      return nullptr;
    }
    return m;
  }

  static PyObject* create_arena() {
    static PyModuleDef def = {PyModuleDef_HEAD_INIT,
                              "arena",
                              "Arena module (stub).",
                              -1,
                              nullptr,
                              nullptr,
                              nullptr,
                              nullptr,
                              nullptr};
    PyObject* m = PyModule_Create(&def);
    if (!m) return nullptr;
    bool ok = false;
    if constexpr (Ruleset::kIsSanma) {
      ok = add_stub_class(
               m, "OneVsTwo",
               make_stub_type<TagOneVsTwo>("libriichi.three.arena.OneVsTwo")) &&
           add_stub_class(
               m, "ThreeWay",
               make_stub_type<TagThreeWay>("libriichi.three.arena.ThreeWay"));
    } else {
      ok = add_stub_class(m, "OneVsThree",
                          make_stub_type<TagOneVsThree>(
                              "libriichi.four.arena.OneVsThree")) &&
           add_stub_class(
               m, "TwoVsTwo",
               make_stub_type<TagTwoVsTwo>("libriichi.four.arena.TwoVsTwo"));
    }
    if (!ok) {
      Py_DECREF(m);
      return nullptr;
    }
    return m;
  }

  static PyObject* create_stat() {
    static PyModuleDef def = {PyModuleDef_HEAD_INIT,
                              "stat",
                              "Statistics module (stub).",
                              -1,
                              nullptr,
                              nullptr,
                              nullptr,
                              nullptr,
                              nullptr};
    PyObject* m = PyModule_Create(&def);
    if (!m) return nullptr;
    if (!add_stub_class(m, "Stat",
                        make_stub_type<TagStat>("libriichi.stat.Stat"))) {
      Py_DECREF(m);
      return nullptr;
    }
    return m;
  }
};

}  // namespace libriichi::py

#endif  // LIBRIICHI_BINDINGS_PY_STUBS_HPP_
