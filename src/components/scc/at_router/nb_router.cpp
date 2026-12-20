#include "nb_router.h"
#include <fmt/core.h>
#include <memory>

namespace scc {
namespace at_router {

namespace crossbar {
template <>
std::unique_ptr<nb_router<tlm::tlm_base_protocol_types>>
create<tlm::tlm_base_protocol_types>(unsigned bus_width, unsigned igress_cnt, unsigned egress_cnt, util::range_lut<unsigned> const& decoder,
                                     std::vector<range_entry> const& tranges) {
    auto rt = std::make_unique<nb_router<tlm::tlm_base_protocol_types>>();
    rt->igress.init(igress_cnt);
    rt->egress.init(egress_cnt);
    // create the decoders and size the iport vector
    rt->decoder.init(igress_cnt, [bus_width, &decoder, &tranges, egress_cnt](char const* name, size_t) {
        return new nb_decoder<tlm::tlm_base_protocol_types>(name, bus_width, egress_cnt, decoder, tranges);
    });
    for(auto i = 0u; i < igress_cnt; ++i) {
        rt->decoder[i].tport.clk(rt->igress[i].clk);
        // rt->igress[i].bind(rt->decoder[i].tport);
        rt->igress[i].fw.bind(rt->decoder[i].tport.fw);
        rt->decoder[i].tport.bw(rt->igress[i].bw);
        rt->igress[i].set_width = rt->decoder[i].tport.set_width;
    }
    // create the arbiter and size the tport vector
    rt->arbiter.init(egress_cnt, [bus_width, igress_cnt](char const* name, size_t) {
        return new nb_arbiter<tlm::tlm_base_protocol_types>(name, bus_width, igress_cnt);
    });
    for(auto i = 0u; i < egress_cnt; ++i) {
        rt->arbiter[i].iport.clk(rt->egress[i].clk);
        rt->arbiter[i].iport.fw(rt->egress[i].fw);
        rt->egress[i].bw(rt->arbiter[i].iport.bw);
        rt->egress[i].set_width = rt->arbiter[i].iport.set_width;
    }
    // connect the decoder iports to the arbiter tport
    for(auto i = 0u; i < igress_cnt; ++i) {
        auto& d = rt->decoder[i];
        for(auto j = 0u; j < egress_cnt; ++j) {
            auto& a = rt->arbiter[j];
            d.iport[j].fw(a.tport[i].fw);
            a.tport[i].bw(d.iport[j].bw);
        }
    }
    return rt;
}
} // namespace crossbar
namespace hub {
template <>
std::unique_ptr<nb_router<tlm::tlm_base_protocol_types>>
create<tlm::tlm_base_protocol_types>(unsigned bus_width, unsigned igress_cnt, unsigned egress_cnt, util::range_lut<unsigned> const& decoder,
                                     std::vector<range_entry> const& tranges) {
    auto rt = std::make_unique<nb_router<tlm::tlm_base_protocol_types>>();
    rt->igress.init(igress_cnt);
    rt->egress.init(egress_cnt);
    // create the decoders and size the iport vector
    rt->decoder.init(1, [bus_width, egress_cnt, &decoder, &tranges](char const* name, size_t) {
        return new nb_decoder<tlm::tlm_base_protocol_types>(name, bus_width, egress_cnt, decoder, tranges);
    });
    for(auto i = 0u; i < egress_cnt; ++i) {
        rt->decoder[0].iport[i].fw(rt->egress[i].fw);
        rt->egress[i].bw(rt->decoder[0].iport[i].bw);
    }
    // create the arbiter and size the tport vector
    rt->arbiter.init(1, [bus_width, igress_cnt](char const* name, size_t) {
        return new nb_arbiter<tlm::tlm_base_protocol_types>(name, bus_width, igress_cnt);
    });
    for(auto i = 0u; i < igress_cnt; ++i) {
        rt->igress[i].fw(rt->arbiter[0].tport[i].fw);
        rt->arbiter[0].tport[i].bw(rt->igress[i].bw);
    }
    // connect the decoder iports to the arbiter tport
    rt->arbiter[0].iport.bind(rt->decoder[0].tport);
    return rt;
}
} // namespace hub
namespace xbar_lat {
template <>
std::unique_ptr<nb_router<tlm::tlm_base_protocol_types>>
create<tlm::tlm_base_protocol_types>(unsigned bus_width, unsigned igress_cnt, unsigned egress_cnt, util::range_lut<unsigned> const& decoder,
                                     std::vector<range_entry> const& tranges) {
    auto rt = std::make_unique<nb_router<tlm::tlm_base_protocol_types>>();
    rt->igress.init(igress_cnt);
    rt->egress.init(egress_cnt);
    // create the decoders and size the iport vector
    rt->decoder.init(igress_cnt, [&decoder, &tranges, egress_cnt, bus_width](char const* name, size_t) {
        return new nb_decoder<tlm::tlm_base_protocol_types>(name, bus_width, egress_cnt, decoder, tranges);
    });
    for(auto i = 0u; i < igress_cnt; ++i) {
        rt->decoder[i].tport.clk(rt->igress[i].clk);
        rt->igress[i].fw.bind(rt->decoder[i].tport.fw);
        rt->decoder[i].tport.bw(rt->igress[i].bw);
        rt->igress[i].set_width = rt->decoder[i].tport.set_width;
    }
    // create the arbiter and size the tport vector
    rt->arbiter.init(egress_cnt, [igress_cnt, bus_width](char const* name, size_t) {
        return new nb_arbiter<tlm::tlm_base_protocol_types>(name, bus_width, igress_cnt);
    });
    for(auto i = 0u; i < egress_cnt; ++i) {
        rt->arbiter[i].iport.clk(rt->egress[i].clk);
        rt->arbiter[i].iport.fw(rt->egress[i].fw);
        rt->egress[i].bw(rt->arbiter[i].iport.bw);
        rt->egress[i].set_width = rt->arbiter[i].iport.set_width;
    }
    rt->pipe.init(igress_cnt * egress_cnt, [egress_cnt](char const* name, size_t s) {
        auto igress = s / egress_cnt;
        auto egress = s % egress_cnt;
        auto n = fmt::format("pipe_i{}_e{}", igress, egress);
        return new nb_pipe<tlm::tlm_base_protocol_types>(n.c_str(), 0);
    });
    // connect the decoder iports to the arbiter tport
    for(auto i = 0u; i < igress_cnt; ++i) {
        auto& d = rt->decoder[i];
        for(auto j = 0u; j < egress_cnt; ++j) {
            auto& p = rt->pipe[i * egress_cnt + j];
            auto& a = rt->arbiter[j];
            d.iport[j].fw(p.tport.fw);
            p.tport.bw(d.iport[j].bw);
            d.iport[j].set_width = p.tport.set_width;
            p.iport.fw(a.tport[i].fw);
            a.tport[i].bw(p.iport.bw);
            a.tport[i].set_width = p.iport.set_width;
        }
    }
    rt->update_width = [](nb_router<tlm::tlm_base_protocol_types>& rt) {
        if(rt.arbiter.size() > 1 && rt.decoder.size() > 1) {
            for(nb_arbiter<tlm::tlm_base_protocol_types>& a : rt.arbiter)
                for(auto& p : a.tport) {
                    if(p.set_width)
                        p.set_width(a.get_buswidth());
                }
            for(auto& d : rt.decoder)
                for(auto& p : d.iport) {
                    if(p.set_width)
                        p.set_width(d.get_buswidth());
                }
        }
    };
    return rt;
}
} // namespace xbar_lat
} // namespace at_router
} // namespace scc