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

#ifndef CLIP_LWTR_TLM_RECORDER_MODULE_H
#define CLIP_LWTR_TLM_RECORDER_MODULE_H

#include "tlm_recording.h"
#include <tlm/nw/lwtr/tlm_recorder_module.h>

namespace clip {
namespace lwtr {
template <unsigned int FLIT_WIDTH> using clip_recorder_module = tlm::nw::lwtr::tlm_recorder_module<clip_cmd, FLIT_WIDTH, clip_types>;
} // namespace lwtr
} // namespace clip

#endif /* CLIP_LWTR_TLM_RECORDER_MODULE_H */
