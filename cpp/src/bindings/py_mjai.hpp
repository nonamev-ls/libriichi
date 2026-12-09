#pragma once

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include "libriichi/agent/mortal_agent.hpp"
#include "libriichi/mjai/event.hpp"
#include "libriichi/ruleset.hpp"
#include "libriichi/state/player_state.hpp"
#include "py_numpy.hpp"

#include <chrono>
#include <cstring>
#include <exception>
#include <string>

namespace libriichi::py {

template <typename Ruleset>
struct MjaiModule {
    struct PyBot {
        PyObject_HEAD
        PyObject* engine;
        state::PlayerState<Ruleset>* state;
        std::uint8_t player_id;
        bool is_oracle;
        std::uint32_t version;
        bool enable_quick_eval;
        bool enable_rule_based_agari_guard;
    };

    static void bot_dealloc(PyObject* self) {
        auto* b = reinterpret_cast<PyBot*>(self);
        Py_XDECREF(b->engine);
        b->engine = nullptr;
        delete b->state;
        b->state = nullptr;
        Py_TYPE(self)->tp_free(self);
    }

    static bool extract_bool_attr(PyObject* obj, const char* attr, bool& out) {
        PyObject* val = PyObject_GetAttrString(obj, attr);
        if (!val) return false;
        const int truthy = PyObject_IsTrue(val);
        Py_DECREF(val);
        if (truthy < 0) return false;
        out = (truthy != 0);
        return true;
    }

    static bool extract_u32_attr(PyObject* obj, const char* attr, std::uint32_t& out) {
        PyObject* val = PyObject_GetAttrString(obj, attr);
        if (!val) return false;
        const unsigned long raw = PyLong_AsUnsignedLong(val);
        Py_DECREF(val);
        if (raw == static_cast<unsigned long>(-1) && PyErr_Occurred()) return false;
        out = static_cast<std::uint32_t>(raw);
        return true;
    }

    static int bot_init(PyObject* self, PyObject* args, PyObject* kwds) {
        static char* kwlist[] = {
            const_cast<char*>("engine"),
            const_cast<char*>("player_id"),
            nullptr,
        };
        PyObject* engine = nullptr;
        unsigned int player_id = 0;
        if (!PyArg_ParseTupleAndKeywords(args, kwds, "OI", kwlist, &engine, &player_id)) {
            return -1;
        }
        if (player_id >= Ruleset::num_players) {
            PyErr_Format(
                PyExc_ValueError,
                "%u is not in range [0, %zu]",
                player_id,
                Ruleset::num_players - 1);
            return -1;
        }

        PyObject* react_batch = PyObject_GetAttrString(engine, "react_batch");
        if (!react_batch) return -1;
        const int callable = PyCallable_Check(react_batch);
        Py_DECREF(react_batch);
        if (!callable) {
            PyErr_SetString(PyExc_ValueError, "missing method react_batch");
            return -1;
        }

        // Verify `name` attribute exists and is a str (matching Rust MortalBatchAgent::new)
        PyObject* name_obj = PyObject_GetAttrString(engine, "name");
        if (!name_obj) return -1;
        if (!PyUnicode_Check(name_obj)) {
            Py_DECREF(name_obj);
            PyErr_SetString(PyExc_TypeError, "engine.name must be a str");
            return -1;
        }
        Py_DECREF(name_obj);

        bool is_oracle = false;
        std::uint32_t version = 0;
        bool enable_quick_eval = true;
        bool enable_rule_based_agari_guard = false;
        if (!extract_bool_attr(engine, "is_oracle", is_oracle) ||
            !extract_u32_attr(engine, "version", version) ||
            !extract_bool_attr(engine, "enable_quick_eval", enable_quick_eval) ||
            !extract_bool_attr(engine, "enable_rule_based_agari_guard", enable_rule_based_agari_guard)) {
            return -1;
        }

        if (version < 1 || version > Ruleset::max_version) {
            PyErr_Format(PyExc_ValueError, "unsupported engine version: %u", version);
            return -1;
        }

        auto* b = reinterpret_cast<PyBot*>(self);
        Py_XDECREF(b->engine);
        delete b->state;

        Py_INCREF(engine);
        b->engine = engine;
        b->player_id = static_cast<std::uint8_t>(player_id);
        b->is_oracle = is_oracle;
        b->version = version;
        b->enable_quick_eval = enable_quick_eval;
        b->enable_rule_based_agari_guard = enable_rule_based_agari_guard;
        b->state = new state::PlayerState<Ruleset>(b->player_id);
        return 0;
    }

    static bool extract_react_batch_result(
        PyObject* res,
        agent::EngineEvalResponse& out) {
        if (!PyTuple_Check(res) || PyTuple_GET_SIZE(res) != 4) {
            PyErr_SetString(PyExc_TypeError, "react_batch must return a 4-tuple (actions, q_values, masks, is_greedy)");
            return false;
        }

        PyObject* py_actions = PyTuple_GET_ITEM(res, 0);
        PyObject* py_q_values = PyTuple_GET_ITEM(res, 1);
        PyObject* py_masks = PyTuple_GET_ITEM(res, 2);
        PyObject* py_greedy = PyTuple_GET_ITEM(res, 3);

        PyObject* act_seq = PySequence_Fast(py_actions, "actions must be a sequence");
        PyObject* q_seq = PySequence_Fast(py_q_values, "q_values must be a sequence");
        PyObject* m_seq = PySequence_Fast(py_masks, "masks must be a sequence");
        PyObject* g_seq = PySequence_Fast(py_greedy, "is_greedy must be a sequence");
        if (!act_seq || !q_seq || !m_seq || !g_seq) {
            Py_XDECREF(act_seq);
            Py_XDECREF(q_seq);
            Py_XDECREF(m_seq);
            Py_XDECREF(g_seq);
            return false;
        }

        const Py_ssize_t batch_n = PySequence_Fast_GET_SIZE(act_seq);
        if (PySequence_Fast_GET_SIZE(q_seq) != batch_n ||
            PySequence_Fast_GET_SIZE(m_seq) != batch_n ||
            PySequence_Fast_GET_SIZE(g_seq) != batch_n) {
            Py_DECREF(act_seq);
            Py_DECREF(q_seq);
            Py_DECREF(m_seq);
            Py_DECREF(g_seq);
            PyErr_SetString(PyExc_ValueError, "react_batch outputs have inconsistent batch lengths");
            return false;
        }

        out.actions.resize(static_cast<std::size_t>(batch_n));
        out.q_values.resize(static_cast<std::size_t>(batch_n));
        out.masks.resize(static_cast<std::size_t>(batch_n));
        out.is_greedy.resize(static_cast<std::size_t>(batch_n));

        for (Py_ssize_t i = 0; i < batch_n; ++i) {
            const Py_ssize_t act_val = PyLong_AsSsize_t(PySequence_Fast_GET_ITEM(act_seq, i));
            if (act_val < 0 || static_cast<std::size_t>(act_val) >= Ruleset::action_space) {
                if (!PyErr_Occurred()) PyErr_SetString(PyExc_ValueError, "action index out of range");
                Py_DECREF(act_seq); Py_DECREF(q_seq); Py_DECREF(m_seq); Py_DECREF(g_seq);
                return false;
            }
            out.actions[static_cast<std::size_t>(i)] = static_cast<std::size_t>(act_val);

            const int g_val = PyObject_IsTrue(PySequence_Fast_GET_ITEM(g_seq, i));
            if (g_val < 0) {
                Py_DECREF(act_seq); Py_DECREF(q_seq); Py_DECREF(m_seq); Py_DECREF(g_seq);
                return false;
            }
            out.is_greedy[static_cast<std::size_t>(i)] = (g_val != 0);

            PyObject* q_row = PySequence_Fast(PySequence_Fast_GET_ITEM(q_seq, i), "q_values row must be a sequence");
            PyObject* m_row = PySequence_Fast(PySequence_Fast_GET_ITEM(m_seq, i), "masks row must be a sequence");
            if (!q_row || !m_row) {
                Py_XDECREF(q_row); Py_XDECREF(m_row);
                Py_DECREF(act_seq); Py_DECREF(q_seq); Py_DECREF(m_seq); Py_DECREF(g_seq);
                return false;
            }
            if (PySequence_Fast_GET_SIZE(q_row) != static_cast<Py_ssize_t>(Ruleset::action_space) ||
                PySequence_Fast_GET_SIZE(m_row) != static_cast<Py_ssize_t>(Ruleset::action_space)) {
                Py_DECREF(q_row); Py_DECREF(m_row);
                Py_DECREF(act_seq); Py_DECREF(q_seq); Py_DECREF(m_seq); Py_DECREF(g_seq);
                PyErr_SetString(PyExc_ValueError, "q_values/masks row length mismatch ACTION_SPACE");
                return false;
            }

            auto& qv = out.q_values[static_cast<std::size_t>(i)];
            auto& mv = out.masks[static_cast<std::size_t>(i)];
            qv.resize(Ruleset::action_space);
            mv.resize(Ruleset::action_space);
            for (std::size_t k = 0; k < Ruleset::action_space; ++k) {
                const double qd = PyFloat_AsDouble(PySequence_Fast_GET_ITEM(q_row, static_cast<Py_ssize_t>(k)));
                if (qd == -1.0 && PyErr_Occurred()) {
                    Py_DECREF(q_row); Py_DECREF(m_row);
                    Py_DECREF(act_seq); Py_DECREF(q_seq); Py_DECREF(m_seq); Py_DECREF(g_seq);
                    return false;
                }
                qv[k] = static_cast<float>(qd);

                const int mb = PyObject_IsTrue(PySequence_Fast_GET_ITEM(m_row, static_cast<Py_ssize_t>(k)));
                if (mb < 0) {
                    Py_DECREF(q_row); Py_DECREF(m_row);
                    Py_DECREF(act_seq); Py_DECREF(q_seq); Py_DECREF(m_seq); Py_DECREF(g_seq);
                    return false;
                }
                mv[k] = mb ? 1 : 0;
            }
            Py_DECREF(q_row);
            Py_DECREF(m_row);
        }

        Py_DECREF(act_seq);
        Py_DECREF(q_seq);
        Py_DECREF(m_seq);
        Py_DECREF(g_seq);
        return true;
    }

    static PyObject* bot_react(
        PyObject* self,
        PyObject* const* args,
        Py_ssize_t nargs,
        PyObject* kwnames) {
        auto* b = reinterpret_cast<PyBot*>(self);
        if (!b->state || !b->engine) {
            PyErr_SetString(PyExc_RuntimeError, "Bot is not initialized");
            return nullptr;
        }
        if (nargs != 1) {
            PyErr_Format(PyExc_TypeError, "react() takes 1 positional argument but %zd were given", nargs);
            return nullptr;
        }
        bool can_act = true;
        if (kwnames != nullptr) {
            const Py_ssize_t nkw = PyTuple_GET_SIZE(kwnames);
            for (Py_ssize_t i = 0; i < nkw; ++i) {
                PyObject* kw = PyTuple_GET_ITEM(kwnames, i);
                const char* kw_str = PyUnicode_AsUTF8(kw);
                if (!kw_str) return nullptr;
                if (std::strcmp(kw_str, "can_act") != 0) {
                    PyErr_Format(PyExc_TypeError, "react() got an unexpected keyword argument '%s'", kw_str);
                    return nullptr;
                }
                const int truthy = PyObject_IsTrue(args[nargs + i]);
                if (truthy < 0) return nullptr;
                can_act = (truthy != 0);
            }
        }

        Py_ssize_t line_len = 0;
        const char* line_ptr = PyUnicode_AsUTF8AndSize(args[0], &line_len);
        if (!line_ptr) return nullptr;
        const std::string line_copy(line_ptr, static_cast<std::size_t>(line_len));

        bool has_reaction = false;
        agent::PreparedDecision<Ruleset> prep;
        std::string quick_json;
        std::string cpp_err;

        Py_BEGIN_ALLOW_THREADS
        try {
            const auto data = mjai::EventWithCanAct<Ruleset>::from_json(line_copy);
            const auto cans = b->state->update(data.event);
            if (can_act && (!data.can_act.has_value() || *data.can_act) && cans.template can_act<Ruleset>()) {
                has_reaction = true;
                prep = agent::MortalDecisionLogic<Ruleset>::prepare(
                    *b->state,
                    b->player_id,
                    b->version,
                    b->enable_quick_eval);
                if (prep.quick_eval_reaction.has_value()) {
                    quick_json = mjai::EventExt<Ruleset>::no_meta(*prep.quick_eval_reaction).to_json();
                }
            }
        } catch (const std::exception& exc) {
            cpp_err = exc.what();
        }
        Py_END_ALLOW_THREADS

        if (!cpp_err.empty()) {
            PyErr_SetString(PyExc_ValueError, cpp_err.c_str());
            return nullptr;
        }
        if (!has_reaction) {
            Py_RETURN_NONE;
        }
        if (prep.quick_eval_reaction.has_value()) {
            return PyUnicode_FromStringAndSize(quick_json.data(), static_cast<Py_ssize_t>(quick_json.size()));
        }

        const auto eval_start = std::chrono::steady_clock::now();
        const Py_ssize_t batch_n = static_cast<Py_ssize_t>(prep.requests.size());
        PyObject* states_list = PyList_New(batch_n);
        PyObject* masks_list = PyList_New(batch_n);
        PyObject* inv_obj = b->is_oracle ? PyList_New(0) : (Py_INCREF(Py_None), Py_None);
        if (!states_list || !masks_list || !inv_obj) {
            Py_XDECREF(states_list);
            Py_XDECREF(masks_list);
            Py_XDECREF(inv_obj);
            return nullptr;
        }

        for (Py_ssize_t i = 0; i < batch_n; ++i) {
            const auto& req = prep.requests[static_cast<std::size_t>(i)];
            PyObject* arr_obs = NumpyBridge::make_float32_2d(req.rows, 34, req.obs.data());
            PyObject* arr_mask = NumpyBridge::make_bool_1d(Ruleset::action_space, req.mask.data());
            if (!arr_obs || !arr_mask) {
                Py_XDECREF(arr_obs);
                Py_XDECREF(arr_mask);
                Py_DECREF(states_list);
                Py_DECREF(masks_list);
                Py_DECREF(inv_obj);
                return nullptr;
            }
            PyList_SET_ITEM(states_list, i, arr_obs);
            PyList_SET_ITEM(masks_list, i, arr_mask);
        }

        PyObject* method_name = PyUnicode_FromString("react_batch");
        if (!method_name) {
            Py_DECREF(states_list);
            Py_DECREF(masks_list);
            Py_DECREF(inv_obj);
            return nullptr;
        }
        PyObject* res = PyObject_CallMethodObjArgs(b->engine, method_name, states_list, masks_list, inv_obj, nullptr);
        Py_DECREF(method_name);
        Py_DECREF(states_list);
        Py_DECREF(masks_list);
        Py_DECREF(inv_obj);
        if (!res) return nullptr;

        agent::EngineEvalResponse eval_resp;
        const bool ok = extract_react_batch_result(res, eval_resp);
        Py_DECREF(res);
        if (!ok) return nullptr;

        eval_resp.eval_time_ns = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - eval_start).count());

        std::string out_json;
        Py_BEGIN_ALLOW_THREADS
        try {
            const auto ev_ext = agent::MortalDecisionLogic<Ruleset>::decode(
                *b->state,
                b->player_id,
                b->enable_rule_based_agari_guard,
                prep,
                eval_resp);
            out_json = ev_ext.to_json();
        } catch (const std::exception& exc) {
            cpp_err = exc.what();
        }
        Py_END_ALLOW_THREADS

        if (!cpp_err.empty()) {
            PyErr_SetString(PyExc_RuntimeError, cpp_err.c_str());
            return nullptr;
        }
        return PyUnicode_FromStringAndSize(out_json.data(), static_cast<Py_ssize_t>(out_json.size()));
    }

    static PyTypeObject& bot_type() {
        static PyMethodDef methods[] = {
            {"react", reinterpret_cast<PyCFunction>(bot_react), METH_FASTCALL | METH_KEYWORDS,
             "React to a single mjai JSON line; returns reaction JSON string or None."},
            {nullptr, nullptr, 0, nullptr},
        };
        static PyTypeObject type = []() {
            PyTypeObject t = {PyVarObject_HEAD_INIT(nullptr, 0)};
            t.tp_name = Ruleset::is_sanma ? "libriichi.three.mjai.Bot" : "libriichi.four.mjai.Bot";
            t.tp_basicsize = sizeof(PyBot);
            t.tp_flags = Py_TPFLAGS_DEFAULT;
            t.tp_dealloc = bot_dealloc;
            t.tp_methods = methods;
            t.tp_init = bot_init;
            t.tp_new = PyType_GenericNew;
            return t;
        }();
        return type;
    }

    static PyModuleDef* module_def() {
        static PyModuleDef def = {
            PyModuleDef_HEAD_INIT,
            "mjai",
            "MJAI bot wrapper.",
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
        if (PyType_Ready(&bot_type()) < 0) return nullptr;
        PyObject* m = PyModule_Create(module_def());
        if (!m) return nullptr;

        Py_INCREF(&bot_type());
        if (PyModule_AddObject(m, "Bot", reinterpret_cast<PyObject*>(&bot_type())) < 0) {
            Py_DECREF(&bot_type());
            Py_DECREF(m);
            return nullptr;
        }
        return m;
    }
};

}  // namespace libriichi::py
