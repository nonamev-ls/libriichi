#pragma once

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include "libriichi/ruleset.hpp"
#include "libriichi/state/player_state.hpp"
#include "py_numpy.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <tuple>

namespace libriichi::py {

template <typename Ruleset>
struct StateModule {
    struct PyActionCandidate {
        PyObject_HEAD
        state::ActionCandidate value;
    };

    struct PyPlayerState {
        PyObject_HEAD
        state::PlayerState<Ruleset>* impl;
    };

    static PyObject* make_action_candidate(const state::ActionCandidate& val) {
        PyActionCandidate* obj = PyObject_New(PyActionCandidate, &action_type());
        if (!obj) return nullptr;
        obj->value = val;
        return reinterpret_cast<PyObject*>(obj);
    }

    // ---- ActionCandidate getters & repr ----
    static PyObject* ac_get_bool(PyObject* self, void* closure) {
        const auto& v = reinterpret_cast<PyActionCandidate*>(self)->value;
        const auto offset = reinterpret_cast<std::uintptr_t>(closure);
        const bool* ptr = reinterpret_cast<const bool*>(reinterpret_cast<const char*>(&v) + offset);
        return PyBool_FromLong(*ptr ? 1 : 0);
    }

    static PyObject* ac_target_actor(PyObject* self, void* /*closure*/) {
        const auto& v = reinterpret_cast<PyActionCandidate*>(self)->value;
        return PyLong_FromUnsignedLong(v.target_actor);
    }

    static PyObject* ac_can_chi(PyObject* self, void* /*closure*/) {
        return PyBool_FromLong(reinterpret_cast<PyActionCandidate*>(self)->value.can_chi() ? 1 : 0);
    }
    static PyObject* ac_can_kan(PyObject* self, void* /*closure*/) {
        return PyBool_FromLong(reinterpret_cast<PyActionCandidate*>(self)->value.can_kan() ? 1 : 0);
    }
    static PyObject* ac_can_agari(PyObject* self, void* /*closure*/) {
        return PyBool_FromLong(reinterpret_cast<PyActionCandidate*>(self)->value.can_agari() ? 1 : 0);
    }
    static PyObject* ac_can_pass(PyObject* self, void* /*closure*/) {
        return PyBool_FromLong(reinterpret_cast<PyActionCandidate*>(self)->value.can_pass() ? 1 : 0);
    }
    static PyObject* ac_can_act(PyObject* self, void* /*closure*/) {
        return PyBool_FromLong(
            reinterpret_cast<PyActionCandidate*>(self)->value.template can_act<Ruleset>() ? 1 : 0);
    }

    static PyObject* ac_repr(PyObject* self) {
        const std::string s = reinterpret_cast<PyActionCandidate*>(self)->value.template repr<Ruleset>();
        return PyUnicode_FromStringAndSize(s.data(), static_cast<Py_ssize_t>(s.size()));
    }

    static PyTypeObject& action_type() {
        static PyGetSetDef getset_4p[] = {
            {"can_discard", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_discard))},
            {"can_chi_low", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_chi_low))},
            {"can_chi_mid", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_chi_mid))},
            {"can_chi_high", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_chi_high))},
            {"can_pon", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_pon))},
            {"can_daiminkan", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_daiminkan))},
            {"can_kakan", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_kakan))},
            {"can_ankan", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_ankan))},
            {"can_riichi", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_riichi))},
            {"can_tsumo_agari", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_tsumo_agari))},
            {"can_ron_agari", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_ron_agari))},
            {"can_ryukyoku", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_ryukyoku))},
            {"target_actor", ac_target_actor, nullptr, nullptr, nullptr},
            {"can_chi", ac_can_chi, nullptr, nullptr, nullptr},
            {"can_kan", ac_can_kan, nullptr, nullptr, nullptr},
            {"can_agari", ac_can_agari, nullptr, nullptr, nullptr},
            {"can_pass", ac_can_pass, nullptr, nullptr, nullptr},
            {"can_act", ac_can_act, nullptr, nullptr, nullptr},
            {nullptr, nullptr, nullptr, nullptr, nullptr},
        };
        static PyGetSetDef getset_3p[] = {
            {"can_discard", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_discard))},
            {"can_chi_low", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_chi_low))},
            {"can_chi_mid", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_chi_mid))},
            {"can_chi_high", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_chi_high))},
            {"can_pon", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_pon))},
            {"can_daiminkan", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_daiminkan))},
            {"can_kakan", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_kakan))},
            {"can_ankan", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_ankan))},
            {"can_riichi", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_riichi))},
            {"can_tsumo_agari", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_tsumo_agari))},
            {"can_ron_agari", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_ron_agari))},
            {"can_ryukyoku", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_ryukyoku))},
            {"can_nukidora", ac_get_bool, nullptr, nullptr, reinterpret_cast<void*>(offsetof(state::ActionCandidate, can_nukidora))},
            {"target_actor", ac_target_actor, nullptr, nullptr, nullptr},
            {"can_chi", ac_can_chi, nullptr, nullptr, nullptr},
            {"can_kan", ac_can_kan, nullptr, nullptr, nullptr},
            {"can_agari", ac_can_agari, nullptr, nullptr, nullptr},
            {"can_pass", ac_can_pass, nullptr, nullptr, nullptr},
            {"can_act", ac_can_act, nullptr, nullptr, nullptr},
            {nullptr, nullptr, nullptr, nullptr, nullptr},
        };
        static PyTypeObject type = []() {
            PyTypeObject t = {PyVarObject_HEAD_INIT(nullptr, 0)};
            t.tp_name = Ruleset::is_sanma
                ? "libriichi.three.state.ActionCandidate"
                : "libriichi.four.state.ActionCandidate";
            t.tp_basicsize = sizeof(PyActionCandidate);
            t.tp_flags = Py_TPFLAGS_DEFAULT;
            t.tp_repr = ac_repr;
            t.tp_getset = Ruleset::is_sanma ? getset_3p : getset_4p;
            t.tp_new = PyType_GenericNew;
            return t;
        }();
        return type;
    }

    // ---- PlayerState lifecycle ----
    static void ps_dealloc(PyObject* self) {
        auto* ps = reinterpret_cast<PyPlayerState*>(self);
        delete ps->impl;
        ps->impl = nullptr;
        Py_TYPE(self)->tp_free(self);
    }

    static int ps_init(PyObject* self, PyObject* args, PyObject* kwds) {
        static char* kwlist[] = {const_cast<char*>("player_id"), nullptr};
        unsigned int pid = 0;
        if (!PyArg_ParseTupleAndKeywords(args, kwds, "I", kwlist, &pid)) {
            return -1;
        }
        if (pid >= Ruleset::num_players) {
            PyErr_Format(
                PyExc_ValueError,
                "%u is not in range [0, %zu]",
                pid,
                Ruleset::num_players - 1);
            return -1;
        }
        auto* ps = reinterpret_cast<PyPlayerState*>(self);
        delete ps->impl;
        try {
            ps->impl = new state::PlayerState<Ruleset>(static_cast<std::uint8_t>(pid));
        } catch (const std::exception& exc) {
            ps->impl = nullptr;
            PyErr_SetString(PyExc_ValueError, exc.what());
            return -1;
        }
        return 0;
    }

    static state::PlayerState<Ruleset>* require_impl(PyObject* self) {
        auto* ptr = reinterpret_cast<PyPlayerState*>(self)->impl;
        if (!ptr) {
            PyErr_SetString(PyExc_RuntimeError, "PlayerState is not initialized");
        }
        return ptr;
    }

    // ---- PlayerState methods ----
    static PyObject* ps_update(PyObject* self, PyObject* arg) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        Py_ssize_t len = 0;
        const char* data = PyUnicode_AsUTF8AndSize(arg, &len);
        if (!data) return nullptr;

        try {
            const state::ActionCandidate cans = impl->update_json(std::string_view(data, static_cast<std::size_t>(len)));
            return make_action_candidate(cans);
        } catch (const std::exception& exc) {
            PyErr_SetString(PyExc_ValueError, exc.what());
            return nullptr;
        }
    }

    static PyObject* ps_validate_reaction(PyObject* self, PyObject* arg) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        Py_ssize_t len = 0;
        const char* data = PyUnicode_AsUTF8AndSize(arg, &len);
        if (!data) return nullptr;

        try {
            impl->validate_reaction_json(std::string_view(data, static_cast<std::size_t>(len)));
            Py_RETURN_NONE;
        } catch (const std::exception& exc) {
            PyErr_SetString(PyExc_ValueError, exc.what());
            return nullptr;
        }
    }

    static PyObject* ps_encode_obs(PyObject* self, PyObject* args, PyObject* kwds) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        static char* kwlist[] = {const_cast<char*>("version"), const_cast<char*>("at_kan_select"), nullptr};
        unsigned int version = 0;
        int at_kan_select = 0;
        if (!PyArg_ParseTupleAndKeywords(args, kwds, "Ip", kwlist, &version, &at_kan_select)) {
            return nullptr;
        }
        try {
            std::vector<float> obs;
            std::array<std::uint8_t, Ruleset::action_space> mask{};
            std::pair<std::size_t, std::size_t> shape;

            Py_BEGIN_ALLOW_THREADS
            shape = Ruleset::obs_shape(static_cast<std::uint32_t>(version));
            std::tie(obs, mask) = impl->encode_obs(static_cast<std::uint32_t>(version), at_kan_select != 0);
            Py_END_ALLOW_THREADS

            PyObject* py_obs = NumpyBridge::make_float32_2d(shape.first, shape.second, obs.data());
            if (!py_obs) return nullptr;
            PyObject* py_mask = NumpyBridge::make_bool_1d(Ruleset::action_space, mask.data());
            if (!py_mask) {
                Py_DECREF(py_obs);
                return nullptr;
            }
            PyObject* tup = PyTuple_New(2);
            if (!tup) {
                Py_DECREF(py_obs);
                Py_DECREF(py_mask);
                return nullptr;
            }
            PyTuple_SET_ITEM(tup, 0, py_obs);
            PyTuple_SET_ITEM(tup, 1, py_mask);
            return tup;
        } catch (const std::exception& exc) {
            PyErr_SetString(PyExc_ValueError, exc.what());
            return nullptr;
        }
    }

    static PyObject* ps_brief_info(PyObject* self, PyObject* /*unused*/) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        try {
            const std::string s = impl->brief_info();
            return PyUnicode_FromStringAndSize(s.data(), static_cast<Py_ssize_t>(s.size()));
        } catch (const std::exception& exc) {
            PyErr_SetString(PyExc_RuntimeError, exc.what());
            return nullptr;
        }
    }

    static PyObject* ps_last_self_tsumo(PyObject* self, PyObject* /*unused*/) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        const auto t = impl->last_self_tsumo();
        if (!t.has_value()) Py_RETURN_NONE;
        const auto s = t->to_string();
        return PyUnicode_FromStringAndSize(s.data(), static_cast<Py_ssize_t>(s.size()));
    }

    static PyObject* ps_last_kawa_tile(PyObject* self, PyObject* /*unused*/) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        const auto t = impl->last_kawa_tile();
        if (!t.has_value()) Py_RETURN_NONE;
        const auto s = t->to_string();
        return PyUnicode_FromStringAndSize(s.data(), static_cast<Py_ssize_t>(s.size()));
    }

    static PyObject* tile_span_to_py_list(std::span<const Tile> tiles) {
        PyObject* list = PyList_New(static_cast<Py_ssize_t>(tiles.size()));
        if (!list) return nullptr;
        for (std::size_t i = 0; i < tiles.size(); ++i) {
            const auto s = tiles[i].to_string();
            PyObject* item = PyUnicode_FromStringAndSize(s.data(), static_cast<Py_ssize_t>(s.size()));
            if (!item) {
                Py_DECREF(list);
                return nullptr;
            }
            PyList_SET_ITEM(list, static_cast<Py_ssize_t>(i), item);
        }
        return list;
    }

    static PyObject* ps_ankan_candidates(PyObject* self, PyObject* /*unused*/) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        return tile_span_to_py_list(impl->ankan_candidates());
    }

    static PyObject* ps_kakan_candidates(PyObject* self, PyObject* /*unused*/) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        return tile_span_to_py_list(impl->kakan_candidates());
    }

    // ---- PlayerState properties ----
    static PyObject* ps_player_id(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyLong_FromUnsignedLong(impl->player_id()) : nullptr;
    }
    static PyObject* ps_kyoku(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyLong_FromUnsignedLong(impl->kyoku()) : nullptr;
    }
    static PyObject* ps_honba(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyLong_FromUnsignedLong(impl->honba()) : nullptr;
    }
    static PyObject* ps_kyotaku(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyLong_FromUnsignedLong(impl->kyotaku()) : nullptr;
    }
    static PyObject* ps_is_oya(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyBool_FromLong(impl->is_oya() ? 1 : 0) : nullptr;
    }
    static PyObject* ps_tehai(PyObject* self, void*) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        const auto& t = impl->tehai();
        return PyBytes_FromStringAndSize(reinterpret_cast<const char*>(t.data()), 34);
    }
    static PyObject* ps_akas_in_hand(PyObject* self, void*) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        const auto& a = impl->akas_in_hand();
        PyObject* list = PyList_New(3);
        if (!list) return nullptr;
        for (std::size_t i = 0; i < 3; ++i) {
            PyObject* v = PyBool_FromLong(a[i] ? 1 : 0);
            if (!v) { Py_DECREF(list); return nullptr; }
            PyList_SET_ITEM(list, static_cast<Py_ssize_t>(i), v);
        }
        return list;
    }
    static PyObject* u8_span_to_py_bytes(std::span<const std::uint8_t> s) {
        return PyBytes_FromStringAndSize(
            reinterpret_cast<const char*>(s.data()),
            static_cast<Py_ssize_t>(s.size()));
    }
    static PyObject* ps_chis(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? u8_span_to_py_bytes(impl->chis()) : nullptr;
    }
    static PyObject* ps_pons(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? u8_span_to_py_bytes(impl->pons()) : nullptr;
    }
    static PyObject* ps_minkans(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? u8_span_to_py_bytes(impl->minkans()) : nullptr;
    }
    static PyObject* ps_ankans(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? u8_span_to_py_bytes(impl->ankans()) : nullptr;
    }
    static PyObject* ps_at_turn(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyLong_FromUnsignedLong(impl->at_turn()) : nullptr;
    }
    static PyObject* ps_shanten(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyLong_FromLong(impl->shanten()) : nullptr;
    }
    static PyObject* ps_waits(PyObject* self, void*) {
        auto* impl = require_impl(self);
        if (!impl) return nullptr;
        const auto& w = impl->waits();
        PyObject* list = PyList_New(34);
        if (!list) return nullptr;
        for (std::size_t i = 0; i < 34; ++i) {
            PyObject* v = PyBool_FromLong(w[i] ? 1 : 0);
            if (!v) { Py_DECREF(list); return nullptr; }
            PyList_SET_ITEM(list, static_cast<Py_ssize_t>(i), v);
        }
        return list;
    }
    static PyObject* ps_last_cans(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? make_action_candidate(impl->last_cans()) : nullptr;
    }
    static PyObject* ps_can_w_riichi(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyBool_FromLong(impl->can_w_riichi() ? 1 : 0) : nullptr;
    }
    static PyObject* ps_self_riichi_declared(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyBool_FromLong(impl->self_riichi_declared() ? 1 : 0) : nullptr;
    }
    static PyObject* ps_self_riichi_accepted(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyBool_FromLong(impl->self_riichi_accepted() ? 1 : 0) : nullptr;
    }
    static PyObject* ps_at_furiten(PyObject* self, void*) {
        auto* impl = require_impl(self);
        return impl ? PyBool_FromLong(impl->at_furiten() ? 1 : 0) : nullptr;
    }

    static PyTypeObject& player_state_type() {
        static PyMethodDef methods[] = {
            {"update", ps_update, METH_O, "Update state from an mjai JSON string and return ActionCandidate."},
            {"validate_reaction", ps_validate_reaction, METH_O, "Validate an mjai reaction JSON string."},
            {"encode_obs", reinterpret_cast<PyCFunction>(ps_encode_obs), METH_VARARGS | METH_KEYWORDS, "Encode observation tensor and action mask."},
            {"brief_info", ps_brief_info, METH_NOARGS, "Return human-readable debug summary."},
            {"last_self_tsumo", ps_last_self_tsumo, METH_NOARGS, "Return last self-drawn tile string or None."},
            {"last_kawa_tile", ps_last_kawa_tile, METH_NOARGS, "Return last discarded tile string or None."},
            {"ankan_candidates", ps_ankan_candidates, METH_NOARGS, "Return list of legal ankan tile strings."},
            {"kakan_candidates", ps_kakan_candidates, METH_NOARGS, "Return list of legal kakan tile strings."},
            {nullptr, nullptr, 0, nullptr},
        };
        static PyGetSetDef getset[] = {
            {"player_id", ps_player_id, nullptr, nullptr, nullptr},
            {"kyoku", ps_kyoku, nullptr, nullptr, nullptr},
            {"honba", ps_honba, nullptr, nullptr, nullptr},
            {"kyotaku", ps_kyotaku, nullptr, nullptr, nullptr},
            {"is_oya", ps_is_oya, nullptr, nullptr, nullptr},
            {"tehai", ps_tehai, nullptr, nullptr, nullptr},
            {"akas_in_hand", ps_akas_in_hand, nullptr, nullptr, nullptr},
            {"chis", ps_chis, nullptr, nullptr, nullptr},
            {"pons", ps_pons, nullptr, nullptr, nullptr},
            {"minkans", ps_minkans, nullptr, nullptr, nullptr},
            {"ankans", ps_ankans, nullptr, nullptr, nullptr},
            {"at_turn", ps_at_turn, nullptr, nullptr, nullptr},
            {"shanten", ps_shanten, nullptr, nullptr, nullptr},
            {"waits", ps_waits, nullptr, nullptr, nullptr},
            {"last_cans", ps_last_cans, nullptr, nullptr, nullptr},
            {"can_w_riichi", ps_can_w_riichi, nullptr, nullptr, nullptr},
            {"self_riichi_declared", ps_self_riichi_declared, nullptr, nullptr, nullptr},
            {"self_riichi_accepted", ps_self_riichi_accepted, nullptr, nullptr, nullptr},
            {"at_furiten", ps_at_furiten, nullptr, nullptr, nullptr},
            {nullptr, nullptr, nullptr, nullptr, nullptr},
        };
        static PyTypeObject type = []() {
            PyTypeObject t = {PyVarObject_HEAD_INIT(nullptr, 0)};
            t.tp_name = Ruleset::is_sanma
                ? "libriichi.three.state.PlayerState"
                : "libriichi.four.state.PlayerState";
            t.tp_basicsize = sizeof(PyPlayerState);
            t.tp_flags = Py_TPFLAGS_DEFAULT;
            t.tp_dealloc = ps_dealloc;
            t.tp_methods = methods;
            t.tp_getset = getset;
            t.tp_init = ps_init;
            t.tp_new = PyType_GenericNew;
            return t;
        }();
        return type;
    }

    static PyModuleDef* module_def() {
        static PyModuleDef def = {
            PyModuleDef_HEAD_INIT,
            "state",
            "Player state machine and feature encoder.",
            -1,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
        };
        return &def;
    }

    static PyObject* create() {
        if (PyType_Ready(&action_type()) < 0) return nullptr;
        if (PyType_Ready(&player_state_type()) < 0) return nullptr;

        PyObject* m = PyModule_Create(module_def());
        if (!m) return nullptr;

        Py_INCREF(&action_type());
        if (PyModule_AddObject(m, "ActionCandidate", reinterpret_cast<PyObject*>(&action_type())) < 0) {
            Py_DECREF(&action_type());
            Py_DECREF(m);
            return nullptr;
        }
        Py_INCREF(&player_state_type());
        if (PyModule_AddObject(m, "PlayerState", reinterpret_cast<PyObject*>(&player_state_type())) < 0) {
            Py_DECREF(&player_state_type());
            Py_DECREF(m);
            return nullptr;
        }
        return m;
    }
};

}  // namespace libriichi::py
