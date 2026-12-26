/*******************************************************************************
 * Copyright 2001 - 2023 Accellera Systems Initiative Inc. (Accellera)
 * Copyright 2023 MINRES Technologies GmbH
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
/*
 *  Created on: Dec 17, 2023
 *      Author: eyck
 */

#ifndef SYSC_SCC_OPT_SIGNAL_PORTS_H
#define SYSC_SCC_OPT_SIGNAL_PORTS_H

#include <systemc>
#include <util/attributes.h>

#if !defined(SC_DISABLE_VIRTUAL_BIND)
#define SCC_VIRT virtual
#define SCC_OVERRIDE override
#else
#define SCC_VIRT     /* non-virtual */
#define SCC_OVERRIDE /* non-virtual */
#endif

#ifdef NCSC
#define SC_API_TEMPLATE_DECL_ _TEMPLATE_DECL_
#endif

namespace scc {
/**
 * \brief A template class for an optional input port with optimized binding.
 *
 * The sc_in_opt class is a specialization of sc_core::sc_in that allows optional binding of 1 part or signal at max.
 *
 * @tparam T The data type of the input port.
 *
 */
template <class T> class sc_in_opt : public sc_core::sc_port<sc_core::sc_signal_in_if<T>, 1, sc_core::SC_ZERO_OR_MORE_BOUND> {
public:
    using data_type = T;
    using if_type = sc_core::sc_signal_in_if<data_type>;
    using base_type = sc_core::sc_port<if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using this_type = sc_in_opt<data_type>;
    using base_port_type = typename base_type::port_type;

    using in_if_type = if_type;
    using in_port_type = base_type;
    using inout_if_type = sc_core::sc_signal_inout_if<data_type>;
    using inout_port_type = sc_core::sc_port<inout_if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;

public:
    sc_in_opt()
    : base_type() {}

    explicit sc_in_opt(const char* name)
    : base_type(name) {}

    explicit sc_in_opt(const in_if_type& interface)
    : base_type(const_cast<in_if_type&>(interface)) {}

    sc_in_opt(const char* name, const in_if_type& interface)
    : base_type(name, const_cast<in_if_type&>(interface)) {}

    explicit sc_in_opt(in_port_type& parent)
    : base_type(parent) {}

    sc_in_opt(const char* name, in_port_type& parent)
    : base_type(name, parent) {}

    explicit sc_in_opt(inout_port_type& parent)
    : base_type() {
        sc_core::sc_port_base::bind(parent);
    }

    sc_in_opt(const char* name, inout_port_type& parent)
    : base_type(name) {
        sc_core::sc_port_base::bind(parent);
    }

    sc_in_opt(this_type& parent)
    : base_type(parent) {}

    sc_in_opt(const char* name, this_type& parent)
    : base_type(name, parent) {}

    sc_in_opt(const this_type&) = delete;

    virtual ~sc_in_opt() = default;

    this_type& operator=(const this_type&) = delete;

    using base_type::bind;

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    SCC_VIRT void bind(const in_if_type& interface) { sc_core::sc_port_base::bind(const_cast<in_if_type&>(interface)); }

    void bind(in_if_type& interface) SCC_OVERRIDE { this->bind(const_cast<const in_if_type&>(interface)); }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    void operator()(const in_if_type& interface) { this->bind(interface); }

    SCC_VIRT void bind(in_port_type& parent) { sc_core::sc_port_base::bind(parent); }

    void operator()(in_port_type& parent) { this->bind(parent); }

    SCC_VIRT void bind(sc_core::sc_port<if_type, 1, sc_core::SC_ONE_OR_MORE_BOUND>& parent) { sc_core::sc_port_base::bind(parent); }

    void operator()(sc_core::sc_port<if_type, 1, sc_core::SC_ONE_OR_MORE_BOUND>& parent) { this->bind(parent); }

    SCC_VIRT void bind(inout_port_type& parent) { sc_core::sc_port_base::bind(parent); }

    void operator()(inout_port_type& parent) { this->bind(parent); }

    SCC_VIRT void bind(sc_core::sc_port<inout_if_type, 1, sc_core::SC_ONE_OR_MORE_BOUND>& parent) { sc_core::sc_port_base::bind(parent); }

    void operator()(sc_core::sc_port<inout_if_type, 1, sc_core::SC_ONE_OR_MORE_BOUND>& parent) { this->bind(parent); }

    SCC_NODISCARD const sc_core::sc_event& default_event() const { return (*this)->default_event(); }

    SCC_NODISCARD const sc_core::sc_event& value_changed_event() const { return (*this)->value_changed_event(); }

    const data_type& read() const { return (*this)->read(); }

    operator const data_type&() const { return (*this)->read(); }

    SCC_NODISCARD bool event() const { return (*this)->event(); }

    SCC_NODISCARD const char* kind() const override { return "sc_in"; }
};

template <typename T>::std::ostream& operator<<(::std::ostream& os, const sc_in_opt<T>& a) { return os << a->read(); }
} // namespace scc

SC_API_TEMPLATE_DECL_ sc_core::sc_port<sc_core::sc_signal_in_if<bool>, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;

namespace scc {
template <> class SC_API sc_in_opt<bool> : public sc_core::sc_port<sc_core::sc_signal_in_if<bool>, 1, sc_core::SC_ZERO_OR_MORE_BOUND> {
public:
    using data_type = bool;

    using if_type = sc_core::sc_signal_in_if<data_type>;
    using base_type = sc_core::sc_port<if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using this_type = sc_in_opt<data_type>;
    using base_port_type = base_type::port_type;

    using in_if_type = if_type;
    using in_port_type = base_type;
    using inout_if_type = sc_core::sc_signal_inout_if<data_type>;
    using inout_port_type = sc_core::sc_port<inout_if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;

public:
    sc_in_opt()
    : base_type() {}

    explicit sc_in_opt(const char* name)
    : base_type(name) {}

    explicit sc_in_opt(const in_if_type& interface)
    : base_type(const_cast<in_if_type&>(interface)) {}

    sc_in_opt(const char* name, const in_if_type& interface)
    : base_type(name, const_cast<in_if_type&>(interface)) {}

    explicit sc_in_opt(in_port_type& parent)
    : base_type(parent) {}

    sc_in_opt(const char* name, in_port_type& parent)
    : base_type(name, parent) {}

    explicit sc_in_opt(inout_port_type& parent)
    : base_type() {
        sc_port_base::bind(parent);
    }

    sc_in_opt(const char* name, inout_port_type& parent)
    : base_type(name) {
        sc_port_base::bind(parent);
    }

    sc_in_opt(this_type& parent)
    : base_type(static_cast<base_port_type&>(parent)) {}

    sc_in_opt(const char* name, this_type& parent)
    : base_type(name, parent) {}

    sc_in_opt(const this_type&) = delete;

    ~sc_in_opt() override = default;

    this_type& operator=(const this_type&) = delete;

    using base_type::bind;

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    SCC_VIRT void bind(const in_if_type& interface) { sc_port_base::bind(const_cast<in_if_type&>(interface)); }

    void bind(in_if_type& interface) SCC_OVERRIDE { this->bind(const_cast<const in_if_type&>(interface)); }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    void operator()(const in_if_type& interface) { this->bind(interface); }

    SCC_VIRT void bind(in_port_type& parent) { sc_port_base::bind(parent); }

    void operator()(in_port_type& parent) { this->bind(parent); }

    SCC_VIRT void bind(inout_port_type& parent) { sc_port_base::bind(parent); }

    void operator()(inout_port_type& parent) { this->bind(parent); }

    const sc_core::sc_event& default_event() const { return (*this)->default_event(); }

    const sc_core::sc_event& value_changed_event() const { return (*this)->value_changed_event(); }

    const sc_core::sc_event& posedge_event() const { return (*this)->posedge_event(); }

    const sc_core::sc_event& negedge_event() const { return (*this)->negedge_event(); }

    const data_type& read() const { return (*this)->read(); }

    operator const data_type&() const { return (*this)->read(); }

    bool event() const { return (*this)->event(); }

    bool posedge() const { return (*this)->posedge(); }

    bool negedge() const { return (*this)->negedge(); }

    const char* kind() const override { return "sc_in"; }
};

} // namespace scc

SC_API_TEMPLATE_DECL_ sc_core::sc_port<sc_core::sc_signal_in_if<sc_dt::sc_logic>, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;

namespace scc {
template <>
class SC_API sc_in_opt<sc_dt::sc_logic>
: public sc_core::sc_port<sc_core::sc_signal_in_if<sc_dt::sc_logic>, 1, sc_core::SC_ZERO_OR_MORE_BOUND> {
public:
    using data_type = sc_dt::sc_logic;

    using if_type = sc_core::sc_signal_in_if<data_type>;
    using base_type = sc_core::sc_port<if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using this_type = sc_in_opt<data_type>;
    using base_port_type = base_type::port_type;

    using in_if_type = if_type;
    using in_port_type = base_type;
    using inout_if_type = sc_core::sc_signal_inout_if<data_type>;
    using inout_port_type = sc_core::sc_port<inout_if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;

public:
    sc_in_opt()
    : base_type() {}

    explicit sc_in_opt(const char* name)
    : base_type(name) {}

    explicit sc_in_opt(const in_if_type& interface)
    : base_type(const_cast<in_if_type&>(interface)) {}

    sc_in_opt(const char* name, const in_if_type& interface)
    : base_type(name, const_cast<in_if_type&>(interface)) {}

    explicit sc_in_opt(in_port_type& parent)
    : base_type(parent) {}

    sc_in_opt(const char* name, in_port_type& parent)
    : base_type(name, parent) {}

    explicit sc_in_opt(inout_port_type& parent)
    : base_type() {
        sc_port_base::bind(parent);
    }

    sc_in_opt(const char* name, inout_port_type& parent)
    : base_type(name) {
        sc_port_base::bind(parent);
    }

    sc_in_opt(this_type& parent)
    : base_type(static_cast<base_port_type&>(parent)) {}

    sc_in_opt(const char* name, this_type& parent)
    : base_type(name, parent) {}

    sc_in_opt(const this_type&) = delete;

    ~sc_in_opt() override = default;

    this_type& operator=(const this_type&) = delete;

    using base_type::bind;

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    SCC_VIRT void bind(const in_if_type& interface) { sc_port_base::bind(const_cast<in_if_type&>(interface)); }

    void bind(in_if_type& interface) SCC_OVERRIDE { this->bind(const_cast<const in_if_type&>(interface)); }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    void operator()(const in_if_type& interface) { this->bind(interface); }

    SCC_VIRT void bind(in_port_type& parent) { sc_port_base::bind(parent); }

    void operator()(in_port_type& parent) { this->bind(parent); }

    SCC_VIRT void bind(inout_port_type& parent) { sc_port_base::bind(parent); }

    void operator()(inout_port_type& parent) { this->bind(parent); }

    const sc_core::sc_event& default_event() const { return (*this)->default_event(); }

    const sc_core::sc_event& value_changed_event() const { return (*this)->value_changed_event(); }

    const sc_core::sc_event& posedge_event() const { return (*this)->posedge_event(); }

    const sc_core::sc_event& negedge_event() const { return (*this)->negedge_event(); }

    const data_type& read() const { return (*this)->read(); }

    operator const data_type&() const { return (*this)->read(); }

    bool event() const { return (*this)->event(); }

    bool posedge() const { return (*this)->posedge(); }

    bool negedge() const { return (*this)->negedge(); }

    const char* kind() const override { return "sc_in"; }
};
/**
 * \brief A template class for an optional input port with optimized binding.
 *
 * The sc_inout_opt class is a specialization of sc_core::sc_inout that allows optional binding of 1 port or signal at max.
 *
 * @tparam T The data type of the input port.
 *
 */
template <class T> class sc_inout_opt : public sc_core::sc_port<sc_core::sc_signal_inout_if<T>, 1, sc_core::SC_ZERO_OR_MORE_BOUND> {
public:
    using data_type = T;

    using if_type = sc_core::sc_signal_inout_if<data_type>;
    using base_type = sc_core::sc_port<if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using this_type = sc_inout_opt<data_type>;

    using in_if_type = sc_core::sc_signal_in_if<data_type>;
    using in_port_type = sc_core::sc_port<in_if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using inout_if_type = if_type;
    using inout_port_type = base_type;

public:
    sc_inout_opt()
    : base_type()
    , m_init_val(0) {}

    explicit sc_inout_opt(const char* name)
    : base_type(name)
    , m_init_val(0) {}

    explicit sc_inout_opt(inout_if_type& interface)
    : base_type(interface)
    , m_init_val(0) {}

    sc_inout_opt(const char* name, inout_if_type& interface)
    : base_type(name, interface)
    , m_init_val(0) {}

    explicit sc_inout_opt(inout_port_type& parent)
    : base_type(parent)
    , m_init_val(0) {}

    sc_inout_opt(const char* name, inout_port_type& parent)
    : base_type(name, parent)
    , m_init_val(0) {}

    sc_inout_opt(this_type& parent)
    : base_type(parent)
    , m_init_val(0) {}

    sc_inout_opt(const char* name, this_type& parent)
    : base_type(name, parent)
    , m_init_val(0) {}

    sc_inout_opt(const this_type&) = delete;

    virtual ~sc_inout_opt() = default;

    SCC_NODISCARD const sc_core::sc_event& default_event() const { return (*this)->default_event(); }

    SCC_NODISCARD const sc_core::sc_event& value_changed_event() const { return (*this)->value_changed_event(); }

    const data_type& read() const { return (*this)->read(); }

    operator const data_type&() const { return (*this)->read(); }

    SCC_NODISCARD bool event() const { return (*this)->event(); }

    void write(const data_type& value) { (*this)->write(value); }

    this_type& operator=(const data_type& value) {
        (*this)->write(value);
        return *this;
    }

    this_type& operator=(const in_if_type& interface) {
        (*this)->write(interface.read());
        return *this;
    }

    this_type& operator=(const in_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    this_type& operator=(const inout_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    this_type& operator=(const this_type& port) { // NOLINT(bugprone-unhandled-self-assignment) -- Assignment writes a signal value,
                                                  // including self-assignment.
        (*this)->write(port->read());
        return *this;
    }

    void initialize(const data_type& value);

    void initialize(const in_if_type& interface) { initialize(interface.read()); }

    void end_of_elaboration() override;

    SCC_NODISCARD const char* kind() const override { return "sc_inout"; }

protected:
    data_type* m_init_val;
};

template <typename T>::std::ostream& operator<<(::std::ostream& os, const sc_inout_opt<T>& a) { return os << a->read(); }

template <class T> inline void sc_inout_opt<T>::initialize(const data_type& value) {
    auto* iface = dynamic_cast<inout_if_type*>(this->get_interface());
    if(iface != 0) {
        iface->write(value);
    } else {
        if(m_init_val == 0) {
            m_init_val = new data_type;
        }
        *m_init_val = value;
    }
}

template <class T> inline void sc_inout_opt<T>::end_of_elaboration() {
    if(m_init_val != 0) {
        write(*m_init_val);
        delete m_init_val;
        m_init_val = 0;
    }
}
} // namespace scc

#ifndef CWR_SYSTEMC
SC_API_TEMPLATE_DECL_ sc_core::sc_port<sc_core::sc_signal_inout_if<bool>, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
#endif

namespace scc {
template <>
class SC_API sc_inout_opt<bool> : public sc_core::sc_port<sc_core::sc_signal_inout_if<bool>, 1, sc_core::SC_ZERO_OR_MORE_BOUND> {
public:
    using data_type = bool;

    using if_type = sc_core::sc_signal_inout_if<data_type>;
    using base_type = sc_core::sc_port<if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using this_type = sc_inout_opt<data_type>;

    using in_if_type = sc_core::sc_signal_in_if<data_type>;
    using in_port_type = sc_core::sc_port<in_if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using inout_if_type = if_type;
    using inout_port_type = base_type;

public:
    sc_inout_opt()
    : base_type()
    , m_init_val(nullptr) {}

    explicit sc_inout_opt(const char* name)
    : base_type(name)
    , m_init_val(nullptr) {}

    explicit sc_inout_opt(inout_if_type& interface)
    : base_type(interface)
    , m_init_val(nullptr) {}

    sc_inout_opt(const char* name, inout_if_type& interface)
    : base_type(name, interface)
    , m_init_val(nullptr) {}

    explicit sc_inout_opt(inout_port_type& parent)
    : base_type(parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(const char* name, inout_port_type& parent)
    : base_type(name, parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(this_type& parent)
    : base_type(parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(const char* name, this_type& parent)
    : base_type(name, parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(const this_type&) = delete;

    ~sc_inout_opt() override = default;

    const sc_core::sc_event& default_event() const { return (*this)->default_event(); }

    const sc_core::sc_event& value_changed_event() const { return (*this)->value_changed_event(); }

    const sc_core::sc_event& posedge_event() const { return (*this)->posedge_event(); }

    const sc_core::sc_event& negedge_event() const { return (*this)->negedge_event(); }

    const data_type& read() const { return (*this)->read(); }

    operator const data_type&() const { return (*this)->read(); }

    bool event() const { return (*this)->event(); }

    bool posedge() const { return (*this)->posedge(); }

    bool negedge() const { return (*this)->negedge(); }

    void write(const data_type& value) { (*this)->write(value); }

    this_type& operator=(const data_type& value) {
        (*this)->write(value);
        return *this;
    }

    this_type& operator=(const in_if_type& interface) {
        (*this)->write(interface.read());
        return *this;
    }

    this_type& operator=(const in_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    this_type& operator=(const inout_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    this_type& operator=(const this_type& port) { // NOLINT(bugprone-unhandled-self-assignment) -- Assignment writes a signal value,
                                                  // including self-assignment.
        (*this)->write(port->read());
        return *this;
    }

    void initialize(const data_type& value);

    void initialize(const in_if_type& interface) { initialize(interface.read()); }

    void end_of_elaboration() override {
        if(m_init_val != nullptr) {
            write(*m_init_val);
            delete m_init_val;
            m_init_val = nullptr;
        }
    }

    const char* kind() const override { return "sc_inout"; }

protected:
    data_type* m_init_val;
};
} // namespace scc

#ifndef CWR_SYSTEMC
SC_API_TEMPLATE_DECL_ sc_core::sc_port<sc_core::sc_signal_inout_if<sc_dt::sc_logic>, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
#endif

namespace scc {
template <>
class SC_API sc_inout_opt<sc_dt::sc_logic>
: public sc_core::sc_port<sc_core::sc_signal_inout_if<sc_dt::sc_logic>, 1, sc_core::SC_ZERO_OR_MORE_BOUND> {
public:
    using data_type = sc_dt::sc_logic;

    using if_type = sc_core::sc_signal_inout_if<data_type>;
    using base_type = sc_core::sc_port<if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using this_type = sc_inout_opt<data_type>;

    using in_if_type = sc_core::sc_signal_in_if<data_type>;
    using in_port_type = sc_core::sc_port<in_if_type, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    using inout_if_type = if_type;
    using inout_port_type = base_type;

public:
    sc_inout_opt()
    : base_type()
    , m_init_val(nullptr) {}

    explicit sc_inout_opt(const char* name)
    : base_type(name)
    , m_init_val(nullptr) {}

    explicit sc_inout_opt(inout_if_type& interface)
    : base_type(interface)
    , m_init_val(nullptr) {}

    sc_inout_opt(const char* name, inout_if_type& interface)
    : base_type(name, interface)
    , m_init_val(nullptr) {}

    explicit sc_inout_opt(inout_port_type& parent)
    : base_type(parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(const char* name, inout_port_type& parent)
    : base_type(name, parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(this_type& parent)
    : base_type(parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(const char* name, this_type& parent)
    : base_type(name, parent)
    , m_init_val(nullptr) {}

    sc_inout_opt(const this_type&) = delete;

    ~sc_inout_opt() override;

    const sc_core::sc_event& default_event() const { return (*this)->default_event(); }

    const sc_core::sc_event& value_changed_event() const { return (*this)->value_changed_event(); }

    const sc_core::sc_event& posedge_event() const { return (*this)->posedge_event(); }

    const sc_core::sc_event& negedge_event() const { return (*this)->negedge_event(); }

    const data_type& read() const { return (*this)->read(); }

    operator const data_type&() const { return (*this)->read(); }

    bool event() const { return (*this)->event(); }

    bool posedge() const { return (*this)->posedge(); }

    bool negedge() const { return (*this)->negedge(); }

    void write(const data_type& value) { (*this)->write(value); }

    this_type& operator=(const data_type& value) {
        (*this)->write(value);
        return *this;
    }

    this_type& operator=(const in_if_type& interface) {
        (*this)->write(interface.read());
        return *this;
    }

    this_type& operator=(const in_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    this_type& operator=(const inout_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    this_type& operator=(const this_type& port) { // NOLINT(bugprone-unhandled-self-assignment) -- Assignment writes a signal value,
                                                  // including self-assignment.
        (*this)->write(port->read());
        return *this;
    }

    void initialize(const data_type& value);

    void initialize(const in_if_type& interface) { initialize(interface.read()); }

    // called when elaboration is done
    void end_of_elaboration() override {
        if(m_init_val != nullptr) {
            write(*m_init_val);
            delete m_init_val;
            m_init_val = nullptr;
        }
    }

    const char* kind() const override { return "sc_inout"; }

protected:
    data_type* m_init_val;
};
/**
 * \brief A template class for an optional input port with optimized binding.
 *
 * The sc_out_opt class is a specialization of sc_core::sc_out that allows optional binding of 1 port or signal at max.
 *
 * @tparam T The data type of the input port.
 *
 */
template <class T> class sc_out_opt : public sc_inout_opt<T> {
public:
    using data_type = T;

    using this_type = sc_out_opt<data_type>;
    using base_type = sc_inout_opt<data_type>;

    using in_if_type = typename base_type::in_if_type;
    using in_port_type = typename base_type::in_port_type;
    using inout_if_type = typename base_type::inout_if_type;
    using inout_port_type = typename base_type::inout_port_type;

public:
    sc_out_opt()
    : base_type() {}

    explicit sc_out_opt(const char* name)
    : base_type(name) {}

    explicit sc_out_opt(inout_if_type& interface)
    : base_type(interface) {}

    sc_out_opt(const char* name, inout_if_type& interface)
    : base_type(name, interface) {}

    explicit sc_out_opt(inout_port_type& parent)
    : base_type(parent) {}

    sc_out_opt(const char* name, inout_port_type& parent)
    : base_type(name, parent) {}

    sc_out_opt(this_type& parent)
    : base_type(parent) {}

    sc_out_opt(const char* name, this_type& parent)
    : base_type(name, parent) {}

    virtual ~sc_out_opt() = default;

    this_type& operator=(const data_type& value) {
        (*this)->write(value);
        return *this;
    }

    this_type& operator=(const in_if_type& interface) {
        (*this)->write(interface.read());
        return *this;
    }

    this_type& operator=(const in_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method) -- Preserve SystemC binding and value-assignment overloads.
    this_type& operator=(const inout_port_type& port) {
        (*this)->write(port->read());
        return *this;
    }

    this_type& operator=(const this_type& port) { // NOLINT(bugprone-unhandled-self-assignment) -- Assignment writes a signal value,
                                                  // including self-assignment.
        (*this)->write(port->read());
        return *this;
    }

    SCC_NODISCARD const char* kind() const override { return "sc_out"; }

private:
public:
    sc_out_opt(const this_type&) = delete;

private:
};

template <class T> inline void sc_trace(sc_core::sc_trace_file* tf, const sc_in_opt<T>& port, const std::string& name) {
    const sc_core::sc_signal_in_if<T>* iface = 0;
    if(sc_core::sc_get_curr_simcontext()->elaboration_done()) {
        iface = dynamic_cast<const sc_core::sc_signal_in_if<T>*>(port.get_interface());
    }
    if(iface)
        sc_trace(tf, iface->read(), name);
    else
        port.add_trace_internal(tf, name);
}

template <class T> inline void sc_trace(sc_core::sc_trace_file* tf, const sc_inout_opt<T>& port, const std::string& name) {
    const sc_core::sc_signal_in_if<T>* iface = 0;
    if(sc_core::sc_get_curr_simcontext()->elaboration_done()) {
        iface = dynamic_cast<const sc_core::sc_signal_in_if<T>*>(port.get_interface());
    }

    if(iface)
        sc_trace(tf, iface->read(), name);
    else
        port.add_trace_internal(tf, name);
}

} // namespace scc

#undef SCC_VIRT

#if defined(_MSC_VER) && !defined(SC_WIN_DLL_WARN)
#pragma warning(pop)
#endif
#endif /* SCC_SRC_SYSC_SCC_OPT_SIGNAL_PORTS_H_ */
