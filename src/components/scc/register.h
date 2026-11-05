/*******************************************************************************
 * Copyright 2016-2021 MINRES Technologies GmbH
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *******************************************************************************/

#ifndef _SYSC_REGISTER_H_
#define _SYSC_REGISTER_H_

#include <cstddef>
#include <memory>

#include "cci/cfg/cci_param_typed.h"
#include "resetable.h"
#include "resource_access_if.h"
#include "scc/report.h"
#include <cci_configuration>
#include <scc/traceable.h>
#include <scc/tracer_base.h>
#include <scc/utilities.h>
#include <sysc/kernel/sc_object.h>
#ifdef _MSC_VER
#include <functional>
#else
#include "util/delegate.h"
#endif
#include <functional>
#include <limits>
#include <sstream>
#include <type_traits>

namespace scc {

namespace impl {
/**
 * some template classes and functions to calculate mask values
 */
template <typename T, bool = std::is_integral<T>::value> class helper {};

template <typename T> class helper<T, true> {
public:
    using Type = T;
    template <typename Type> constexpr Type get_max_uval() const {
        return std::numeric_limits<Type>::is_signed ? -1 : std::numeric_limits<Type>::max();
    }
};

template <typename T> class helper<T, false> {
public:
    using Type = typename T::StorageType;
    template <typename Type> constexpr Type get_max_uval() const {
        return std::numeric_limits<Type>::is_signed ? -1 : std::numeric_limits<Type>::max();
    }
};

template <typename Type> constexpr Type get_max_uval() {
    return std::numeric_limits<Type>::is_signed ? -1 : std::numeric_limits<Type>::max();
}

/**
 * @class sc_register
 * @brief a simple register implementation
 *
 * A simple register implementation taking a certain data type. The sc_register does not hold the value itself,
 * the data storage needs to be provided. It only provides some resource access interface and handled callbacks for read
 * and write accesses
 *
 * @tparam DATATYPE
 */
template <typename DATATYPE> class sc_register : public sc_core::sc_object, public resource_access_if, public traceable {
public:
    using this_type = sc_register<DATATYPE>;

    cci::cci_param<bool> enable_tracing;
    cci::cci_param<bool> enable_side_effect;
    //! \brief the reset value
    cci::cci_param<DATATYPE> res_val;
    //! \brief the SW read mask
    cci::cci_param<DATATYPE>  rdmask;
    //! \brief the SW write mask
    cci::cci_param<DATATYPE>  wrmask;
    /**
     * @fn  sc_register(sc_core::sc_module_name, DATATYPE&, const DATATYPE, resetable&,
     * DATATYPE=get_max_uval<DATATYPE>(), DATATYPE=get_max_uval<DATATYPE>())
     * @brief the constructor
     *
     * @param nm the instance name
     * @param storage the storage data structure
     * @param reset_val the reset value
     * @param owner the owning object which needs to implement the resettable interface
     * @param rdmask the SW read mask
     * @param wrmask the SW write mask
     */
    sc_register(sc_core::sc_module_name nm, DATATYPE& storage, const DATATYPE reset_val, resetable& owner,
                DATATYPE rdmask = get_max_uval<DATATYPE>(), DATATYPE wrmask = get_max_uval<DATATYPE>())
    : sc_core::sc_object(nm)
    , enable_tracing{std::string(name()) + ".enableTracing", scc::tracer_base::get_default_trace_enable(),
                     "enables tracing of this register", cci::CCI_ABSOLUTE_NAME}
    , enable_side_effect{std::string(name()) + ".enableSideEffect", true, "enables side effect in debug read/write operations",
                         cci::CCI_ABSOLUTE_NAME}
    , res_val(std::string(nm) + ".reset_value", reset_val)
    , rdmask(std::string(nm) + ".read_mask", rdmask)
    , wrmask(std::string(nm) + ".write_mask", wrmask)
    , storage(storage) {
        owner.register_resource(this);
        res_val.lock();
    }
    /**
     * @fn  ~sc_register()
     * @brief desctructor
     *
     */
    ~sc_register() = default;
    /**
     * @fn bool is_trace_enabled()const
     * @brief returns of this component shall be traced
     *
     * @return true if this component shall be traced
     */
    bool is_trace_enabled() const override { return enable_tracing.get_value(); }
    /**
     * @brief return the name of the resource
     *
     * @return the name
     */
    char const* full_name() const override { return name(); };
    /**
     * @fn size_t size()const
     * @brief get the size of this register in bytes
     *
     * @return
     */
    size_t size() const override { return sizeof(DATATYPE); }
    /**
     * @fn void reset()
     * @brief reset the register
     *
     */
    void reset() override {
        DATATYPE r(res_val);
        if(wr_cb) {
            sc_core::sc_time d;
            wr_cb(*this, r, d);
        }
        storage = r;
    }
    /**
     * @fn bool write(const uint8_t*, size_t, uint64_t=0, sc_core::sc_time=sc_core::SC_ZERO_TIME)
     * @brief write function from resource_access_if
     *
     * @param data to be written
     * @param length of data to be written in bytes
     * @param offset of the write to the baseaddress of the register
     * @param d offset of the time in a time domain wrt. the SystemC simulator time (e.g. when using loosly-timed
     * modeling)
     * @return true if access is successful
     */
    bool write(const uint8_t* data, size_t length, uint64_t offset, sc_core::sc_time& d) override {
        SCC_ASSERT("Access out of range" && offset + length <= sizeof(DATATYPE));
        auto temp(storage);
        auto beg = reinterpret_cast<uint8_t*>(&temp) + offset;
        std::copy(data, data + length, beg);
        if(wr_cb)
            return wr_cb(*this, temp, d);
        storage = (temp & wrmask) | (storage & ~wrmask);
        return true;
    }
    /**
     * @fn bool read(uint8_t*, size_t, uint64_t=0, sc_core::sc_time=sc_core::SC_ZERO_TIME)const
     * @brief read function from resource_access_if
     *
     * @param data to be read
     * @param length of data to be written in bytes
     * @param offset of the write to the baseaddress of the register
     * @param d offset of the time in a time domain wrt. the SystemC simulator time (e.g. when using loosly-timed
     * modeling)
     * @return true if access is successful
     */
    bool read(uint8_t* data, size_t length, uint64_t offset, sc_core::sc_time& d) const override {
        SCC_ASSERT("Access out of range" && offset + length <= sizeof(DATATYPE));
        auto temp(storage);
        if(rd_cb) {
            if(!rd_cb(*this, temp, d))
                return false;
        } else
            temp &= rdmask;
        auto beg = reinterpret_cast<uint8_t*>(&temp) + offset;
        std::copy(beg, beg + length, data);
        return true;
    }
    /**
     * @fn bool write_dbg(const uint8_t*, size_t, uint64_t=0)
     * @brief debug write function from resource_access_if
     *
     * @param data to be written
     * @param length of data to be written in bytes
     * @param offset of the write to the baseaddress of the register
     * @return true if access is successful
     */
    bool write_dbg(const uint8_t* data, size_t length, uint64_t offset = 0) override {
        if(enable_side_effect.get_value()) {
            sc_core::sc_time d;
            return write(data, length, offset, d);
        }

        if(length > sizeof(DATATYPE))
            return false;
        auto temp(storage);
        auto beg = reinterpret_cast<uint8_t*>(&temp) + offset;
        std::copy(data, data + length, beg);
        storage = (temp & wrmask) | (storage & ~wrmask);
        return true;
    }
    /**
     * @fn bool read_dbg(uint8_t*, size_t, uint64_t=0)const
     * @brief debug read function from resource_access_if
     *
     * @param data to be read
     * @param length of data to be written in bytes
     * @param offset of the write to the baseaddress of the register
     * @return true if access is successful
     */
    bool read_dbg(uint8_t* data, size_t length, uint64_t offset = 0) const override {
        if(enable_side_effect.get_value()) {
            sc_core::sc_time d;
            return read(data, length, offset, d);
        }

        SCC_ASSERT("Offset out of range" && offset == 0);
        if(length != sizeof(DATATYPE))
            return false;
        *reinterpret_cast<DATATYPE*>(data) = storage;
        return true;
    }
    /**
     * @fn  operator DATATYPE()const
     * @brief cast operator to get underlying storage
     *
     */
    operator DATATYPE() const { return storage; }
    /**
     * @fn DATATYPE get()const
     * @brief get the underlying storage
     *
     * @return
     */
    DATATYPE get() const { return storage; }
    /**
     * @fn void put(DATATYPE)const
     * @brief write to the underlying storage
     *
     * @param data the new value
     */
    void put(DATATYPE data) const { storage = data; }
    /**
     * @fn this_type& operator =(DATATYPE)
     * @brief assignment operator
     *
     * @param other the new value
     * @return reference to this
     */
    this_type& operator=(DATATYPE other) {
        storage = other;
        return *this;
    }
    /**
     * @brief unary or
     *
     * @param other the other value
     * @return reference to this
     */
    this_type& operator|=(DATATYPE other) {
        storage |= other;
        return *this;
    }
    /**
     * @brief unary and
     *
     * @param other the other value
     * @return reference to this
     */
    this_type& operator&=(DATATYPE other) {
        storage &= other;
        return *this;
    }
    /**
     * @brief set the read callback
     *
     * The read callback is triggered upon a read request without forwarding the annotated time
     * this is primary for backward compatibility
     *
     * @param read_cb the callback functor
     */
    void set_read_cb(std::function<bool(const this_type&, DATATYPE&)> read_cb) {
        rd_cb = [read_cb](const this_type& reg, DATATYPE& data, sc_core::sc_time& delay) { return read_cb(reg, data); };
    }
    /**
     * @brief set the read callback
     *
     * The read callback functor triggered upon a read request.
     *
     * @param read_cb the callback functor
     */
    void set_read_cb(std::function<bool(const this_type&, DATATYPE&, sc_core::sc_time&)> read_cb) { rd_cb = read_cb; }
    /**
     * @brief set the write callback
     *
     * The write callback functor is triggered upon a write request without forwarding the annotated time
     * this is primary for backward compatibility
     *
     * @param write_cb the callback functor
     */
    void set_write_cb(std::function<bool(this_type&, const DATATYPE&)> write_cb) {
        wr_cb = [write_cb](this_type& reg, DATATYPE& data, sc_core::sc_time& delay) { return write_cb(reg, data); };
    }
    /**
     * @brief set the write callback triggered upon a write request
     *
     * The write callback functor is triggered upon a write request.
     *
     * @param write_cb the callback functor
     */
    void set_write_cb(std::function<bool(this_type&, const DATATYPE&, sc_core::sc_time&)> write_cb) { wr_cb = write_cb; }
    /**
     * @fn void trace(sc_core::sc_trace_file*)const
     * @brief trace the register value to the given trace file
     *
     * @param trf the trace file
     */
    void trace(sc_core::sc_trace_file* trf) const override { sc_core::sc_trace(trf, storage, this->name()); }

private:
    const char* kind() const override { return "sc_register"; }

    DATATYPE& storage;
    std::function<bool(const this_type&, DATATYPE&, sc_core::sc_time&)> rd_cb;
    std::function<bool(this_type&, DATATYPE&, sc_core::sc_time&)> wr_cb;

#ifdef _MSC_VER
    std::function<bool(const this_type&, DATATYPE&, sc_core::sc_time&)> rd_dlgt;
    std::function<bool(this_type&, DATATYPE&, sc_core::sc_time&)> wr_dlgt;
#else
    util::delegate<bool(const this_type&, DATATYPE&, sc_core::sc_time&)> rd_dlgt;
    util::delegate<bool(this_type&, DATATYPE&, sc_core::sc_time&)> wr_dlgt;
#endif
};
} // namespace impl
//! import the implementation into the scc namespace
template <typename DATATYPE> using sc_register = impl::sc_register<typename impl::helper<DATATYPE>::Type>;

template <typename DATATYPE> struct sc_register_w_storage {
    static_assert(std::is_copy_constructible<DATATYPE>::value, "DATATYPE must be default constructible");

    DATATYPE v;
    sc_register<DATATYPE> r;

    sc_register_w_storage(sc_core::sc_module_name nm, const DATATYPE reset_val, resetable& owner,
                          DATATYPE rdmask = impl::get_max_uval<DATATYPE>(), DATATYPE wrmask = impl::get_max_uval<DATATYPE>())
    : v(reset_val)
    , r(nm, v, reset_val, owner, rdmask, wrmask) {
    }
};

/**
 * an indexed register aka a register file of a certain type
 */
template <typename DATATYPE, size_t SIZE, size_t START = 0> class sc_register_indexed : public indexed_resource_access_if {
public:
    using BASE_DATA_TYPE = typename impl::helper<DATATYPE>::Type;

    using value_type = sc_register<DATATYPE>;
    using pointer = value_type*;
    /**
     * the constructor
     *
     * @param nm
     * @param storage
     * @param reset_val
     * @param owner
     * @param rdmask
     * @param wrmask
     */
    sc_register_indexed(
        sc_core::sc_module_name nm, std::array<DATATYPE, SIZE>& storage, const DATATYPE reset_val, resetable& owner,
        BASE_DATA_TYPE rdmask = std::numeric_limits<BASE_DATA_TYPE>::is_signed ? -1 : std::numeric_limits<BASE_DATA_TYPE>::max(),
        BASE_DATA_TYPE wrmask = std::numeric_limits<BASE_DATA_TYPE>::is_signed ? -1 : std::numeric_limits<BASE_DATA_TYPE>::max()) {

        _reg_field.init(START + SIZE, [&](const char* name, size_t idx) -> pointer {
            return new sc_register<DATATYPE>(name, storage[idx], reset_val, owner, rdmask, wrmask);
        });
    }

    /**
     * the destructor
     */
    ~sc_register_indexed() override {}
    /**
     * get the size of the register file
     *
     * @return the size
     */
    size_t size() override { return SIZE; };
    /**
     * set the read callback triggered upon a read request without forwarding the annotated time
     * this is primary for backward compatibility
     *
     * @param read_cb
     */
    void set_read_cb(std::function<bool(size_t, const sc_register<DATATYPE>&, DATATYPE&)> read_cb) {
        rd_cb = read_cb;
        for(size_t idx = START; idx < SIZE + START; ++idx)
            _reg_field[idx].set_read_cb([this, idx](const sc_register<DATATYPE>& reg, DATATYPE& dt) { return this->rd_cb(idx, reg, dt); });
    }
    /**
     * set the read callback triggered upon a read request
     *
     * @param read_cb
     */
    void set_read_cb(std::function<bool(size_t, const sc_register<DATATYPE>&, DATATYPE&, sc_core::sc_time&)> read_cb) {
        rd_time_cb = read_cb;
        for(size_t idx = START; idx < SIZE + START; ++idx)
            _reg_field[idx].set_read_cb([this, idx](const sc_register<DATATYPE>& reg, DATATYPE& dt, sc_core::sc_time& delay) {
                return this->rd_time_cb(idx, reg, dt, delay);
            });
    }
    /**
     * set the write callback triggered upon a write request without forwarding the annotated time
     * this is primary for backward compatibility
     *
     * @param write_cb
     */
    void set_write_cb(std::function<bool(size_t, sc_register<DATATYPE>&, DATATYPE const&)> write_cb) {
        wr_cb = write_cb;
        for(size_t idx = START; idx < SIZE + START; ++idx)
            _reg_field[idx].set_write_cb([this, idx](sc_register<DATATYPE>& reg, const DATATYPE& dt) { return this->wr_cb(idx, reg, dt); });
    }
    /**
     * set the write callback triggered upon a write request
     *
     * @param write_cb
     */
    void set_write_cb(std::function<bool(size_t, sc_register<DATATYPE>&, DATATYPE const&, sc_core::sc_time&)> write_cb) {
        wr_time_cb = write_cb;
        for(size_t idx = START; idx < SIZE + START; ++idx)
            _reg_field[idx].set_write_cb([this, idx](sc_register<DATATYPE>& reg, const DATATYPE& dt, sc_core::sc_time& delay) {
                return this->wr_time_cb(idx, reg, dt, delay);
            });
    }
    /**
     * Element access operator
     *
     * @param idx the index
     * @return the data reference at the index
     */
    reference operator[](size_t idx) noexcept override { return _reg_field[idx]; }
    /**
     * const element access operator
     *
     * @param idx
     * @return the data reference at the index
     */
    const_reference operator[](size_t idx) const noexcept override { return _reg_field[idx]; }
    /**
     * Element access operator
     *
     * @param idx the index
     * @return the data reference at the index
     */
    reference at(size_t idx) override {
        assert("access out of bound" && idx < SIZE);
        return _reg_field[idx];
    }
    /**
     * const element access operator
     *
     * @param idx
     * @return the data reference at the index
     */
    const_reference at(size_t idx) const override {
        assert("access out of bound" && idx < SIZE);
        return _reg_field[idx];
    }

private:
    sc_core::sc_vector<value_type> _reg_field;
    std::function<bool(size_t, sc_register<DATATYPE>&, DATATYPE const&)> wr_cb;
    std::function<bool(size_t, sc_register<DATATYPE>&, DATATYPE const&, sc_core::sc_time&)> wr_time_cb;
    std::function<bool(size_t, sc_register<DATATYPE> const&, DATATYPE&)> rd_cb;
    std::function<bool(size_t, sc_register<DATATYPE> const&, DATATYPE&, sc_core::sc_time&)> rd_time_cb;
};
/**
 * alias class to map template argument read an write mask to constructor arguments
 */
template <typename DATATYPE, DATATYPE WRMASK = impl::get_max_uval<DATATYPE>(), DATATYPE RDMASK = impl::get_max_uval<DATATYPE>()>
class sc_register_masked : public sc_register<DATATYPE> {
public:
    sc_register_masked(sc_core::sc_module_name nm, DATATYPE& storage, const DATATYPE reset_val, resetable& owner)
    : sc_register<DATATYPE>(nm, storage, reset_val, owner, RDMASK, WRMASK) {}
};

/**
 * an indexed register aka a register file of a certain type
 */
template <typename DATATYPE, size_t SIZE> struct sc_register_mem : public indexed_resource_access_if {
    using this_type = sc_register_mem<DATATYPE, SIZE>;
    using store_t = DATATYPE;

private:
    struct mem_wrapper : public resource_access_if {
        ~mem_wrapper() = default;
        char const* full_name() const override { return "memory"; };
        std::size_t size() const override { return sizeof(DATATYPE); };
        void reset() override { elem = 0; };
        bool write(const uint8_t* data, std::size_t length, uint64_t offset, sc_core::sc_time& d) override {
            assert("Access out of range" && offset + length <= sizeof(DATATYPE));
            auto temp(elem);
            auto beg = reinterpret_cast<uint8_t*>(&temp) + offset;
            std::copy(data, data + length, beg);
            if(owner.wr_cb)
                return owner.wr_cb(owner, this->offset + offset, temp, d);
            elem = temp;
            return true;
        };
        bool read(uint8_t* data, std::size_t length, uint64_t offset, sc_core::sc_time& d) const override {
            assert("Access out of range" && offset + length <= sizeof(DATATYPE));
            auto temp(elem);
            if(owner.rd_cb) {
                if(!owner.rd_cb(owner, this->offset + offset, temp, d))
                    return false;
            }
            auto beg = reinterpret_cast<uint8_t*>(&temp) + offset;
            std::copy(beg, beg + length, data);
            return true;
        };
        bool write_dbg(const uint8_t* data, std::size_t length, uint64_t offset = 0) override {
            assert("Offset out of range" && offset == 0);
            if(length != sizeof(DATATYPE))
                return false;
            elem = *reinterpret_cast<const DATATYPE*>(data);
            return true;
        };
        bool read_dbg(uint8_t* data, std::size_t length, uint64_t offset = 0) const override {
            assert("Offset out of range" && offset == 0);
            if(length != sizeof(DATATYPE))
                return false;
            *reinterpret_cast<DATATYPE*>(data) = elem;
            return true;
        };

        mem_wrapper(sc_register_mem& owner, DATATYPE& e, size_t of)
        : owner(owner)
        , elem{e}
        , offset(of) {}

        sc_register_mem& owner;
        DATATYPE& elem;
        size_t offset;
    };

public:
    /**
     * the constructor
     *
     * @param nm
     * @param storage
     * @param reset_val
     * @param owner
     * @param rdmask
     * @param wrmask
     */
    sc_register_mem(sc_core::sc_module_name nm, std::array<DATATYPE, SIZE>& storage, const DATATYPE reset_val, resetable& owner) {
        _reg_field.init(SIZE,
                        [this, &storage](const char* name, size_t idx) -> pointer { return new mem_wrapper(*this, storage[idx], idx); });
    }
    /**
     * the destructor
     */
    ~sc_register_mem() override {}
    /**
     * get the size of the register file
     *
     * @return the size
     */
    size_t size() override { return SIZE; };
    /**
     * Element access operator
     *
     * @param idx the index
     * @return the data reference at the index
     */
    reference operator[](size_t idx) noexcept override { return _reg_field[idx]; }
    /**
     * const element access operator
     *
     * @param idx
     * @return the data reference at the index
     */
    const_reference operator[](size_t idx) const noexcept override { return _reg_field[idx]; }
    /**
     * Element access operator
     *
     * @param idx the index
     * @return the data reference at the index
     */
    reference at(size_t idx) override {
        assert("access out of bound" && idx < SIZE);
        return _reg_field[idx];
    }
    /**
     * const element access operator
     *
     * @param idx
     * @return the data reference at the index
     */
    const_reference const at(size_t idx) const override {
        assert("access out of bound" && idx < SIZE);
        return _reg_field[idx];
    }
    /**
     * @brief set the read callback
     *
     * The read callback functor triggered upon a read request.
     *
     * @param read_cb the callback functor
     */
    void set_read_cb(std::function<bool(const this_type&, size_t offset, DATATYPE&, sc_core::sc_time&)> read_cb) { rd_cb = read_cb; }
    /**
     * @brief set the write callback triggered upon a write request
     *
     * The write callback functor is triggered upon a write request.
     *
     * @param write_cb the callback functor
     */
    void set_write_cb(std::function<bool(this_type&, size_t offset, const DATATYPE&, sc_core::sc_time&)> write_cb) { wr_cb = write_cb; }

private:
    sc_core::sc_vector<value_type> _reg_field;
    std::function<bool(const this_type&, size_t offset, DATATYPE&, sc_core::sc_time&)> rd_cb;
    std::function<bool(this_type&, size_t offset, DATATYPE&, sc_core::sc_time&)> wr_cb;
};
} // namespace scc

#endif /* _SYSC_REGISTER_H_ */
