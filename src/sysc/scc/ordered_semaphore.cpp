/*******************************************************************************
 * Copyright 2019 MINRES Technologies GmbH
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

#include "ordered_semaphore.h"
#include "report.h"
#include "sysc/communication/sc_communication_ids.h"
#include "sysc/kernel/sc_wait.h"
#include <limits>
#include <util/strprintf.h>

#include <memory>

namespace scc {

using namespace sc_core;

// ----------------------------------------------------------------------------
//  CLASS : sc_semaphore
//
//  The sc_semaphore primitive channel class.
// ----------------------------------------------------------------------------

// error reporting
namespace {
int checked_semaphore_value(unsigned initial) {
    if(initial > static_cast<unsigned>(std::numeric_limits<int>::max())) {
        SC_REPORT_ERROR(sc_core::SC_ID_INVALID_SEMAPHORE_VALUE_, "ordered semaphore capacity exceeds INT_MAX");
        return 0;
    }
    return static_cast<int>(initial);
}
auto gen_unique_event_name(const char* modifier) -> std::string {
    auto str = std::string("$$$$kernel_event$$$$_") + "_" + modifier;
    return std::string(sc_core::sc_gen_unique_name(str.c_str(), false));
}
} // namespace

void ordered_semaphore::set_capacity(unsigned c) {
    if(typeid(*this) == typeid(ordered_semaphore)) {
        if(c > static_cast<unsigned>(std::numeric_limits<int>::max())) {
            report_error(sc_core::SC_ID_INVALID_SEMAPHORE_VALUE_);
            return;
        }
        auto diff = static_cast<int>(capacity) - static_cast<int>(c);
        capacity = c;
        value -= diff;
        if(value > 0)
            free_evt.notify(sc_core::SC_ZERO_TIME);
    } else {
        SCCWARN(SCMOD) << "cannot resize fixed size ordered semaphore";
    }
}

void ordered_semaphore::trace(sc_core::sc_trace_file* tf) const {
    if(value_traceable) {
        value_ref->trace(tf);
    }
}

void ordered_semaphore::report_error(const char* id, const char* add_msg) const {
    auto msg = !add_msg ? util::strprintf("semaphore '%s'", name()) : util::strprintf("%s: semaphore '%s'", add_msg, name());
    SC_REPORT_ERROR(id, msg.c_str());
}

// constructors
ordered_semaphore::ordered_semaphore(unsigned init_value)
: sc_core::sc_object(sc_core::sc_gen_unique_name("semaphore"))
, free_evt(gen_unique_event_name("free_event").c_str())
, value(checked_semaphore_value(init_value))
, capacity(static_cast<unsigned>(value)) {
    if(value < 0) {
        report_error(sc_core::SC_ID_INVALID_SEMAPHORE_VALUE_);
    }
}

ordered_semaphore::ordered_semaphore(const char* name, unsigned init_value, bool value_traceable)
: sc_object(name)
, free_evt(gen_unique_event_name("free_event").c_str())
, value(checked_semaphore_value(init_value))
, capacity(static_cast<unsigned>(value))
, value_traceable(value_traceable) {
    if(value < 0) {
        report_error(sc_core::SC_ID_INVALID_SEMAPHORE_VALUE_);
    }
    if(value_traceable)
        value_ref = scc::make_unique<scc::sc_ref_variable<int>>(std::string(basename()) + "_count", value, true);
}

// interface methods

// lock (take) the semaphore, block if not available
auto ordered_semaphore::wait(unsigned priority) -> int {
    queue.at(priority).push_back(sc_core::sc_get_current_process_handle());
    while(in_use()) {
        sc_core::wait(free_evt);
    }
    --value;
    if(value_ref)
        value_ref->notify();
    return value;
}

// lock (take) the semaphore, return -1 if not available

auto ordered_semaphore::trywait() -> int {
    if(value == 0) {
        return -1;
    }
    --value;
    if(value_ref)
        value_ref->notify();
    return value;
}

// unlock (give) the semaphore

auto ordered_semaphore::post() -> int {
    if(capacity && value == static_cast<int>(capacity)) {
        SCCWARN(SCMOD) << "post() called on entirely free semaphore!";
    } else {
        ++value;
        if(value_ref)
            value_ref->notify();
    }
    if(value > 0)
        free_evt.notify(sc_core::SC_ZERO_TIME);
    return value;
}

} // namespace scc
