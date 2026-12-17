/*******************************************************************************
 * Copyright 2016-2025 MINRES Technologies GmbH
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

#ifndef CLIP_LWTR_TLM_RECORDING_H
#define CLIP_LWTR_TLM_RECORDING_H

#include <array>
#include <clip/clip_tlm.h>
#include <lwtr/lwtr.h>
#include <string>

namespace clip {
inline void record(::lwtr::access& ar, clip_payload const& trans) {
    static const std::array<std::string, 3> commands{{"FLIT", "CREDIT", "CRDRTN"}};
    ar& ::lwtr::field("ptr", reinterpret_cast<uintptr_t>(&trans));
    ar& ::lwtr::field("type", commands.at(static_cast<unsigned>(trans.get_command())));
}
} // namespace clip

#endif /* CLIP_LWTR_TLM_RECORDING_H */
