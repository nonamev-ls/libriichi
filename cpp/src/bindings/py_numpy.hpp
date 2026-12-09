#pragma once

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <cstdint>
#include <cstring>

namespace libriichi::py {

class NumpyBridge {
public:
    static bool ensure_initialized() {
        auto& inst = instance();
        if (inst.ready_) return true;

        PyObject* np = PyImport_ImportModule("numpy");
        if (!np) return false;

        inst.empty_fn_ = PyObject_GetAttrString(np, "empty");
        inst.float32_dtype_ = PyObject_GetAttrString(np, "float32");
        inst.bool_dtype_ = PyObject_GetAttrString(np, "bool_");
        Py_DECREF(np);

        if (!inst.empty_fn_ || !inst.float32_dtype_ || !inst.bool_dtype_) {
            Py_CLEAR(inst.empty_fn_);
            Py_CLEAR(inst.float32_dtype_);
            Py_CLEAR(inst.bool_dtype_);
            return false;
        }
        inst.ready_ = true;
        return true;
    }

    static PyObject* make_float32_2d(std::size_t rows, std::size_t cols, const float* src) {
        if (!ensure_initialized()) return nullptr;
        auto& inst = instance();

        PyObject* r_obj = PyLong_FromSize_t(rows);
        PyObject* c_obj = PyLong_FromSize_t(cols);
        if (!r_obj || !c_obj) {
            Py_XDECREF(r_obj);
            Py_XDECREF(c_obj);
            return nullptr;
        }
        PyObject* shape = PyTuple_New(2);
        if (!shape) {
            Py_DECREF(r_obj);
            Py_DECREF(c_obj);
            return nullptr;
        }
        PyTuple_SET_ITEM(shape, 0, r_obj);
        PyTuple_SET_ITEM(shape, 1, c_obj);

        PyObject* args = PyTuple_New(2);
        if (!args) {
            Py_DECREF(shape);
            return nullptr;
        }
        PyTuple_SET_ITEM(args, 0, shape);
        Py_INCREF(inst.float32_dtype_);
        PyTuple_SET_ITEM(args, 1, inst.float32_dtype_);

        PyObject* arr = PyObject_CallObject(inst.empty_fn_, args);
        Py_DECREF(args);
        if (!arr) return nullptr;

        Py_buffer view{};
        if (PyObject_GetBuffer(arr, &view, PyBUF_WRITABLE | PyBUF_C_CONTIGUOUS) != 0) {
            Py_DECREF(arr);
            return nullptr;
        }
        const std::size_t nbytes = rows * cols * sizeof(float);
        if (static_cast<std::size_t>(view.len) != nbytes) {
            PyBuffer_Release(&view);
            Py_DECREF(arr);
            PyErr_SetString(PyExc_RuntimeError, "unexpected numpy float32 buffer size");
            return nullptr;
        }
        if (nbytes > 0) {
            std::memcpy(view.buf, src, nbytes);
        }
        PyBuffer_Release(&view);
        return arr;
    }

    static PyObject* make_bool_1d(std::size_t len, const std::uint8_t* src) {
        if (!ensure_initialized()) return nullptr;
        auto& inst = instance();

        PyObject* len_obj = PyLong_FromSize_t(len);
        if (!len_obj) return nullptr;

        PyObject* args = PyTuple_New(2);
        if (!args) {
            Py_DECREF(len_obj);
            return nullptr;
        }
        PyTuple_SET_ITEM(args, 0, len_obj);
        Py_INCREF(inst.bool_dtype_);
        PyTuple_SET_ITEM(args, 1, inst.bool_dtype_);

        PyObject* arr = PyObject_CallObject(inst.empty_fn_, args);
        Py_DECREF(args);
        if (!arr) return nullptr;

        Py_buffer view{};
        if (PyObject_GetBuffer(arr, &view, PyBUF_WRITABLE | PyBUF_C_CONTIGUOUS) != 0) {
            Py_DECREF(arr);
            return nullptr;
        }
        if (static_cast<std::size_t>(view.len) != len) {
            PyBuffer_Release(&view);
            Py_DECREF(arr);
            PyErr_SetString(PyExc_RuntimeError, "unexpected numpy bool buffer size");
            return nullptr;
        }
        if (len > 0) {
            auto* dst = static_cast<std::uint8_t*>(view.buf);
            for (std::size_t i = 0; i < len; ++i) {
                dst[i] = src[i] ? 1 : 0;
            }
        }
        PyBuffer_Release(&view);
        return arr;
    }

private:
    static NumpyBridge& instance() {
        static NumpyBridge inst;
        return inst;
    }

    bool ready_ = false;
    PyObject* empty_fn_ = nullptr;
    PyObject* float32_dtype_ = nullptr;
    PyObject* bool_dtype_ = nullptr;
};

}  // namespace libriichi::py
