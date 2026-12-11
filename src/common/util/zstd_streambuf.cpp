/*******************************************************************************
 * Copyright 2026 MINRES Technologies GmbH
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

#include "zstd_streambuf.h"

util::zstd_streambuf::zstd_streambuf(const std::string& path)
: file(fopen(path.c_str(), "rb"))
, buffer(size_t{64} * 1024)
, inbuf(size_t{64} * 1024) {
    if(!file)
        throw std::runtime_error("fopen failed");

    dctx = ZSTD_createDCtx();
    if(!dctx)
        throw std::runtime_error("ZSTD_createDCtx failed");

    setg(buffer.data(), buffer.data(), buffer.data());
}

util::zstd_streambuf::~zstd_streambuf() {
    if(dctx)
        ZSTD_freeDCtx(dctx);

    if(file)
        fclose(file);
}

auto util::zstd_streambuf::underflow() -> int_type {
    size_t in_size = fread(inbuf.data(), 1, inbuf.size(), file);
    if(in_size == 0)
        return traits_type::eof();

    size_t out_size = ZSTD_decompressDCtx(dctx, buffer.data(), buffer.size(), inbuf.data(), in_size);
    if(ZSTD_isError(out_size))
        return traits_type::eof();

    setg(buffer.data(), buffer.data(), buffer.data() + out_size);
    return traits_type::to_int_type(*gptr());
}
