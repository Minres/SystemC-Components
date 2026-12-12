/*******************************************************************************
 * Copyright 2022 MINRES Technologies GmbH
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

#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#endif
#include "hierarchy_dumper.h"
#include "report.h"
#include "tracer.h"
#include <deque>
#include <fmt/format.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <rapidjson/istreamwrapper.h>
#include <rapidjson/ostreamwrapper.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/rapidjson.h>
#include <regex>
#include <scc/utilities.h>
#include <sstream>
#include <tlm>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <string>
#include <typeinfo>
#ifdef __GNUG__
#include <cstdlib>
#include <cxxabi.h>
#endif

namespace scc {
using namespace rapidjson;
using writer_type = PrettyWriter<OStreamWrapper>;

namespace {
#ifdef __GNUG__
std::string demangle(const char* name) {
    int status = -4; // some arbitrary value to eliminate the compiler warning
    // enable c++11 by passing the flag -std=c++11 to g++
    std::unique_ptr<char, void (*)(void*)> res{abi::__cxa_demangle(name, nullptr, nullptr, &status), std::free};
    return (status == 0) ? res.get() : name;
}
#else
// does nothing if not g++
std::string demangle(const char* name) { return name; }
#endif
std::string demangle(const char* name);

template <class T> std::string type(const T& t) { return demangle(typeid(t).name()); }

unsigned object_counter{0};

struct Module;

struct Port {
    std::string const fullname;
    std::string const name;
    void const* port_if{nullptr};
    bool input{false};
    std::string const type;
    std::string const sig_name;
    std::string const id{fmt::format("{}", ++object_counter)};
    Module* const owner;

    Port(std::string fullname, std::string name, void const* ptr, bool input, std::string type, Module& owner, std::string sig_name = "")
    : fullname(std::move(fullname))
    , name(std::move(name))
    , port_if(ptr)
    , input(input)
    , type(std::move(type))
    , sig_name(std::move(sig_name))
    , owner(&owner) {}
};

struct Module {
    std::string const fullname;
    std::string const name;
    std::string const type;
    Module* const parent;
    std::string const id{fmt::format("{}", ++object_counter)};
    std::deque<std::unique_ptr<Module>> submodules;
    std::deque<Port> ports;

    Module(std::string fullname, std::string name, std::string type, Module& parent)
    : fullname(std::move(fullname))
    , name(std::move(name))
    , type(std::move(type))
    , parent(&parent) {}
    Module(std::string fullname, std::string name, std::string type)
    : fullname(std::move(fullname))
    , name(std::move(name))
    , type(std::move(type))
    , parent(nullptr) {}
};

const std::unordered_set<std::string> ignored_entities = {"tlm_initiator_socket",
                                                          "sc_export",
                                                          "sc_thread_process",
                                                          "sc_signal",
                                                          "sc_object",
                                                          "sc_fifo",
                                                          "sc_method_process",
                                                          "sc_mutex",
                                                          "sc_vector",
                                                          "sc_semaphore_ordered",
                                                          "sc_variable",
                                                          "sc_prim_channel",
                                                          "tlm_signal",
                                                          "tlm_fifo",
                                                          "sc_register",
                                                          "sc_buffer"};

const std::unordered_set<std::string> module_entities = {
    "sc_module",      "uvm::uvm_root",    "uvm::uvm_test",       "uvm::uvm_env",    "uvm::uvm_component",
    "uvm::uvm_agent", "uvm::uvm_monitor", "uvm::uvm_scoreboard", "uvm::uvm_driver", "uvm::uvm_sequencer"};

std::string indent{"    "};
std::string operator*(std::string const& str, const unsigned int level) {
    std::ostringstream ss;
    for(unsigned int i = 0; i < level; i++)
        ss << str;
    return ss.str();
}

#if TLM_VERSION_MAJOR == 2 and TLM_VERSION_MINOR == 0 ///< version minor level ( numeric )
#if TLM_VERSION_PATCH == 6                            ///< version patch level ( numeric )
#define GET_EXPORT_IF(tptr) tptr->get_base_export().get_interface()
#define GET_PORT_IF(tptr) tptr->get_base_port().get_interface()
#elif TLM_VERSION_PATCH == 5
#define GET_EXPORT_IF(tptr) tptr->get_export_base().get_interface()
#define GET_PORT_IF(tptr) tptr->get_port_base().get_interface()
#else
#define NO_TLM_EXTRACT
#endif
#endif

std::vector<std::string> scan_object(sc_core::sc_object const* obj, Module& current_module, unsigned const level);

std::unique_ptr<Module> scan_sc_module(const sc_core::sc_module* mod, Module* current_module = nullptr, unsigned const level = 0) {
    auto m = current_module ? new Module(mod->name(), mod->basename(), type(*mod), *current_module)
                            : new Module(mod->name(), mod->basename(), type(*mod));
    std::unordered_set<std::string> keep_outs;
    for(auto* child : mod->get_child_objects()) {
        const std::string child_name{child->basename()};
        if(child_name.substr(0, 3) == "$$$")
            continue;
        if(!keep_outs.empty()) {
            auto it = std::find_if(std::begin(keep_outs), std::end(keep_outs), [&child_name](std::string const& e) {
                return child_name.size() > e.size() && child_name.substr(0, e.size()) == e;
            });
            if(it != std::end(keep_outs))
                continue;
        }
        auto ks = scan_object(child, *m, level + 1);
        if(ks.size())
            for(auto& s : ks)
                keep_outs.insert(s);
    }

    std::deque<Port> ports;
    std::copy_if(m->ports.begin(), m->ports.end(), std::back_inserter(ports),
                 [&keep_outs](Port const& p) { return keep_outs.count(p.name) == 0; });
    if(m->ports.size() != ports.size())
        m->ports = std::move(ports);
    return std::unique_ptr<Module>{m};
}
std::vector<std::string> scan_object(sc_core::sc_object const* obj, Module& current_module, unsigned const level) {
    std::string name{obj->basename()};
    if(name.substr(0, 3) == "$$$")
        return {};
    SCCDEBUG() << indent * level << obj->name() << "(" << obj->kind() << "), id=" << (object_counter + 1);
    std::string kind{obj->kind()};
    if(auto const* mod = dynamic_cast<sc_core::sc_module const*>(obj)) {
        current_module.submodules.push_back(scan_sc_module(mod, &current_module, level));
    } else if(kind == "sc_clock") {
        auto const* prim_chan = dynamic_cast<sc_core::sc_prim_channel const*>(obj);
        current_module.submodules.emplace_back(new Module(obj->name(), name, type(*obj), current_module));
        current_module.submodules.back()->ports.emplace_back(std::string(obj->name()) + "." + name, name, prim_chan, false, obj->kind(),
                                                             *current_module.submodules.back(), obj->basename());
#ifndef NO_TLM_EXTRACT
#ifndef NCSC
    } else if(auto const* tptr = dynamic_cast<tlm::tlm_base_socket_if const*>(obj)) {
        auto cat = tptr->get_socket_category();
        bool input = (cat & tlm::TLM_TARGET_SOCKET) == tlm::TLM_TARGET_SOCKET;
        if(input) {
            current_module.ports.emplace_back(obj->name(), name, GET_EXPORT_IF(tptr), input, kind, current_module);
            return {name + "_port", name + "_port_0"};
        } else {
            current_module.ports.emplace_back(obj->name(), name, GET_PORT_IF(tptr), input, kind, current_module);
            return {name + "_export", name + "_export_0"};
        }
#endif
#endif
    } else if(auto const* optr = dynamic_cast<sc_core::sc_port_base const*>(obj)) {
        sc_core::sc_interface const* if_ptr = optr->get_interface();
        auto const* if_obj = dynamic_cast<sc_core::sc_prim_channel const*>(if_ptr);
        bool is_input = kind == "sc_in" || kind == "sc_fifo_in";
        current_module.ports.emplace_back(obj->name(), name, if_obj ? static_cast<void const*>(if_obj) : static_cast<void const*>(if_ptr),
                                          is_input, obj->kind(), current_module, if_obj ? if_obj->basename() : "");
    } else if(auto const* optr = dynamic_cast<sc_core::sc_export_base const*>(obj)) {
        sc_core::sc_interface const* pointer = optr->get_interface();
        current_module.ports.emplace_back(obj->name(), name, pointer, true, obj->kind(), current_module);
#if defined(RECORD_UVM_ANALYSIS)
    } else if(kind == "sc_object" && dynamic_cast<sc_core::sc_interface const*>(obj)) {
        auto const* ifptr = dynamic_cast<sc_core::sc_interface const*>(obj);
        currentModule.ports.push_back(Port(obj->name(), name, ifptr, false, obj->kind(), currentModule));
#endif
    } else if(ignored_entities.find(kind) == ignored_entities.end()) {
        SCCWARN() << "object not known (" << kind << ")";
    }
    return {};
}

using stack_t = std::deque<Module const*>;
using registry_t = std::unordered_map<void const*, std::vector<Port*>>;

void collect_ports_rec(Module& m, registry_t& registry) {
    for(auto& port : m.ports)
        registry[port.port_if].emplace_back(&port);
    for(auto& child : m.submodules)
        collect_ports_rec(*child, registry);
}

using breadcrumb_t = std::tuple<Module*, bool>;
bool get_path_to(Module const* i, std::vector<breadcrumb_t>& bread_crumb, std::unordered_set<Module*>& visited) {
    auto current_mod = std::get<0>(bread_crumb.back());
    bool upwards = std::get<1>(bread_crumb.back());
    if(current_mod == i)
        return true;
    if(visited.count(current_mod))
        return false;
    visited.insert(current_mod);
    for(auto& c : current_mod->submodules) {
        bread_crumb.emplace_back(c.get(), false);
        if(get_path_to(i, bread_crumb, visited))
            return true;
        bread_crumb.pop_back();
    }
    if(upwards && current_mod->parent) {
        bread_crumb.emplace_back(current_mod->parent, true);
        if(get_path_to(i, bread_crumb, visited))
            return true;
        bread_crumb.pop_back();
    }
    return false;
}

void infer_implicit_ports(Module& m) {
    registry_t registry;
    collect_ports_rec(m, registry);
    for(auto& entry : registry) {
        auto& ports = entry.second;
        if(ports.size() > 1) {
            auto o = std::find_if(std::begin(ports), std::end(ports), [](Port const* p) -> bool { return !p->input; });
            auto i = std::find_if(std::begin(ports), std::end(ports), [](Port const* p) -> bool { return p->input; });
            while(o != std::end(ports)) {
                Port* start_port = *o;
                Module* start_mod = start_port->owner;
                while(i != std::end(ports)) {
                    Port* end_port = *i;
                    std::vector<breadcrumb_t> bread_crumb{std::make_tuple(start_mod, true)};
                    std::unordered_set<Module*> visited;
                    if(get_path_to(end_port->owner, bread_crumb, visited) && bread_crumb.size() > 1) {
                        void const* port_if = end_port->port_if;
                        auto last_upwards = false;
                        while(bread_crumb.size() > 1) {
                            auto mod = std::get<0>(bread_crumb.back());
                            auto upwards = std::get<1>(bread_crumb.back());
                            auto port_iter = std::find_if(std::begin(mod->ports), std::end(mod->ports),
                                                          [port_if](Port const& p) -> bool { return p.port_if == port_if; });
                            if(port_iter == std::end(mod->ports) && upwards == last_upwards) {
                                std::ostringstream oss;
                                auto ref_port = upwards ? start_port : end_port;
                                oss << mod->fullname << "." << ref_port->name;
                                mod->ports.emplace_back(oss.str(), ref_port->name, port_if, !upwards, ref_port->type, *mod);
                            }
                            last_upwards = upwards;
                            bread_crumb.pop_back();
                        }
                    }
                    i++;
                }
                o++;
            }
        }
    }
}
void generate_elk(std::ostream& e, Module const& module, unsigned level = 0) {
    SCCDEBUG() << module.name;
    unsigned num_in{0}, num_out{0};
    for(auto& port : module.ports)
        if(port.input)
            num_in++;
        else
            num_out++;
    if(!module.ports.size() && !module.submodules.size())
        return;
    e << indent * level << "node " << module.name << " {"
      << "\n";
    level++;
    e << indent * level << "layout [ size: 50, " << std::max(80U, std::max(num_in, num_out) * 20) << " ]\n";
    e << indent * level << "portConstraints: FIXED_SIDE\n";
    e << indent * level << "label \"" << module.name << "\"\n";

    for(auto& port : module.ports) {
        SCCDEBUG() << "    " << port.name;
        auto side = port.input ? "WEST" : "EAST";
        e << indent * level << "port " << port.name << " { ^port.side: " << side << " label '" << port.name << "' }\n";
    }

    for(auto& m : module.submodules)
        generate_elk(e, *m, level);
    // Draw edges module <-> submodule:
    for(auto& srcport : module.ports) {
        if(srcport.port_if)
            for(auto& tgtmod : module.submodules) {
                for(auto& tgtport : tgtmod->ports) {
                    if(tgtport.port_if == srcport.port_if)
                        e << indent * level << "edge " << srcport.fullname << " -> " << tgtport.fullname << "\n";
                }
            }
    }
    // Draw edges submodule -> submodule:
    for(auto& srcmod : module.submodules) {
        for(auto& srcport : srcmod->ports) {
            if(!srcport.input && srcport.port_if)
                for(auto& tgtmod : module.submodules) {
                    for(auto& tgtport : tgtmod->ports) {
                        if(srcmod->fullname == tgtmod->fullname && tgtport.fullname == srcport.fullname)
                            continue;
                        if(tgtport.port_if == srcport.port_if && tgtport.input)
                            e << indent * level << "edge " << srcport.fullname << " -> " << tgtport.fullname << "\n";
                    }
                }
        }
    }
    level--;
    e << indent * level << "}\n"
      << "\n";
}

void generate_port_json(writer_type& writer, hierarchy_dumper::file_type type, const scc::Port& p) {
    writer.StartObject();
    {
        writer.Key("id");
        writer.String(p.id.c_str());
        if(type != hierarchy_dumper::D3JSON) {
            writer.Key("labels");
            writer.StartArray();
            {
                writer.StartObject();
                {
                    writer.Key("text");
                    writer.String(p.name.c_str());
                }
                writer.EndObject();
            }
            writer.EndArray();
            writer.Key("width");
            writer.Uint(6);
            writer.Key("height");
            writer.Uint(6);
            writer.Key("layoutOptions");
            writer.StartObject();
            {
                writer.Key("port.side");
                writer.String(p.input ? "WEST" : "EAST");
            }
            writer.EndObject();
            if(type == hierarchy_dumper::DBGJSON) {
                writer.Key("type");
                writer.String(p.type.c_str());
                writer.Key("input");
                writer.Bool(p.input);
                writer.Key("interface");
                writer.Uint64(reinterpret_cast<uintptr_t>(p.port_if));
            }
        } else {
            writer.Key("direction");
            writer.String(p.input ? "INPUT" : "OUTPUT");
            writer.Key("hwMeta");
            writer.StartObject();
            {
                writer.Key("name");
                writer.String(p.name.c_str());
                // writer.Key("cssClass"); writer.String("node-style0");
                // writer.Key("cssStyle"); writer.String("fill:red");
                writer.Key("connectedAsParent");
                writer.Bool(false);
            }
            writer.EndObject();
            writer.Key("properties");
            writer.StartObject();
            {
                writer.Key("side");
                writer.String(p.input ? "WEST" : "EAST");
                // writer.Key("index"); writer.Int(0);
            }
            writer.EndObject();
            writer.Key("children");
            writer.StartArray();
            writer.EndArray();
        }
    }
    writer.EndObject();
}

void generate_edge_json(writer_type& writer, const scc::Port& srcport, const scc::Port& tgtport) {
    writer.StartObject();
    {
        auto edge_name = fmt::format("{}", ++object_counter);
        writer.Key("id");
        writer.String(edge_name.c_str());
        writer.Key("sources");
        writer.StartArray();
        { writer.String(srcport.id.c_str()); }
        writer.EndArray();
        writer.Key("targets");
        writer.StartArray();
        { writer.String(tgtport.id.c_str()); }
        writer.EndArray();
    }
    writer.EndObject();
}

void generate_edge_d3_json(writer_type& writer, const scc::Module& srcmod, const scc::Port& srcport, const scc::Module& tgtmod,
                           const scc::Port& tgtport) {
    writer.StartObject();
    {
        auto edge_name = fmt::format("{}", ++object_counter);
        writer.Key("id");
        writer.String(edge_name.c_str());
        writer.Key("source");
        writer.String(srcmod.id.c_str());
        writer.Key("sourcePort");
        writer.String(srcport.id.c_str());
        writer.Key("target");
        writer.String(tgtmod.id.c_str());
        writer.Key("targetPort");
        writer.String(tgtport.id.c_str());
        writer.Key("hwMeta");
        writer.StartObject();
        {
            if(srcport.sig_name.size()) {
                writer.Key("name");
                writer.String(srcport.sig_name.c_str());
            } else if(tgtport.sig_name.size()) {
                writer.Key("name");
                writer.String(tgtport.sig_name.c_str());
            } else {
                writer.Key("name");
                writer.String(fmt::format("{}_to_{}", srcport.name, tgtport.name).c_str());
            }
            // writer.Key("cssClass"); writer.String("link-style0");
            // writer.Key("cssStyle"); writer.String("stroke:red");
        }
        writer.EndObject();
    }
    writer.EndObject();
}

void generate_mod_json(writer_type& writer, hierarchy_dumper::file_type type, Module const& module, unsigned level = 0) {
    unsigned num_in{0}, num_out{0};
    for(auto& port : module.ports)
        if(port.input)
            num_in++;
        else
            num_out++;
    writer.StartObject();
    {
        writer.Key("id");
        writer.String(module.id.c_str());
        // process ports
        writer.Key("ports");
        writer.StartArray();
        {
            for(auto& p : module.ports)
                generate_port_json(writer, type, p);
        }
        writer.EndArray();
        // process modules
        if(type == hierarchy_dumper::D3JSON && module.parent)
            writer.Key("_children");
        else
            writer.Key("children");
        writer.StartArray();
        {
            for(auto& c : module.submodules)
                generate_mod_json(writer, type, *c, level * 1);
        }
        writer.EndArray();
        // process connections
        if(type == hierarchy_dumper::D3JSON && module.parent)
            writer.Key("_edges");
        else
            writer.Key("edges");
        writer.StartArray();
        {
            // Draw edges module <-> submodule:
            for(auto& srcport : module.ports) {
                if(srcport.port_if) {
                    for(auto& tgtmod : module.submodules) {
                        for(auto& tgtport : tgtmod->ports) {
                            if(tgtport.port_if == srcport.port_if) {
                                if(type == hierarchy_dumper::D3JSON) {
                                    generate_edge_d3_json(writer, module, srcport, *tgtmod, tgtport);
                                } else {
                                    generate_edge_json(writer, srcport, tgtport);
                                }
                            }
                        }
                    }
                }
            }
            // Draw edges submodule -> submodule:
            for(auto& srcmod : module.submodules) {
                for(auto& srcport : srcmod->ports) {
                    if(!srcport.input && srcport.port_if) {
                        for(auto& tgtmod : module.submodules) {
                            for(auto& tgtport : tgtmod->ports) {
                                if(srcmod->fullname == tgtmod->fullname && tgtport.fullname == srcport.fullname) {
                                    continue;
                                }
                                if(tgtport.port_if == srcport.port_if && tgtport.input) {
                                    if(type == hierarchy_dumper::D3JSON) {
                                        generate_edge_d3_json(writer, *srcmod, srcport, *tgtmod, tgtport);
                                    } else {
                                        generate_edge_json(writer, srcport, tgtport);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        writer.EndArray();
        if(type != hierarchy_dumper::D3JSON) {
            writer.Key("labels");
            writer.StartArray();
            {
                writer.StartObject();
                {
                    writer.Key("text");
                    writer.String(module.name.c_str());
                }
                writer.EndObject();
            }
            writer.EndArray();
            writer.Key("width");
            writer.Uint(50);
            writer.Key("height");
            writer.Uint(std::max(80U, std::max(num_in, num_out) * 20));
            if(type == hierarchy_dumper::DBGJSON) {
                writer.Key("name");
                writer.String(module.name.c_str());
                writer.Key("type");
                writer.String(module.type.c_str());
                writer.Key("topmodule");
                writer.Bool(!module.parent);
            }
        } else {
            writer.Key("hwMeta");
            writer.StartObject();
            {
                writer.Key("name");
                writer.String(module.name.c_str());
                writer.Key("cls");
                writer.String(module.type.c_str());
                // writer.Key("bodyText"); writer.String(module.type.c_str());
                writer.Key("maxId");
                writer.Uint(object_counter);
                writer.Key("isExternalPort");
                writer.Bool(false);
                // writer.Key("cssClass"); writer.String("node-style0");
                // writer.Key("cssStyle"); writer.String("fill:red");
            }
            writer.EndObject();
            writer.Key("properties");
            writer.StartObject();
            {
                writer.Key("org.eclipse.elk.layered.mergeEdges");
                writer.Uint(1);
                writer.Key("org.eclipse.elk.portConstraints");
                writer.String("FIXED_SIDE");
            }
            writer.EndObject();
        }
    }
    writer.EndObject();
}

std::unique_ptr<Module> scan_object_tree(std::vector<sc_core::sc_object*> top_objects = sc_core::sc_get_top_level_objects()) {
    if(top_objects.size() == 1 && std::string(top_objects[0]->kind()) == "sc_module" &&
       std::string(top_objects[0]->basename()).substr(0, 3) != "$$$") {
        SCCDEBUG() << top_objects[0]->name() << "(" << top_objects[0]->kind() << ")";
        auto* mod = dynamic_cast<sc_core::sc_module*>(top_objects.front());
        return scan_sc_module(mod);
    } else {
        SCCDEBUG() << "sc_main ( function sc_main() )";
        auto top_module = scc::make_unique<Module>("sc_main", "sc_main", "sc_main()");
        for(auto* child : top_objects)
            scan_object(child, *top_module, 1);
        return top_module;
    }
}

#ifdef SCC_DEBUG_DUMPER
void dump_module_tree(Module& top, unsigned ident = 0) {
    std::string padding(ident, ' ');
    std::cout << padding << "M:" << top.name << '\n';
    padding.append(4, ' ');
    for(auto const& port : top.ports) {
        if(port.input)
            std::cout << fmt::format("{}I:{} {:p}\n", padding, port.name, port.port_if);
        else
            std::cout << fmt::format("{}O:{} {:p}\n", padding, port.name, port.port_if);
    }
    for(auto const& module : top.submodules) {
        dump_module_tree(*module, ident + 4);
    }
}
#endif

void dump_structure(std::ostream& e, hierarchy_dumper::file_type format, std::vector<sc_core::sc_object*> const& top_objects) {
    auto top_module = top_objects.empty() ? scan_object_tree() : scan_object_tree(top_objects);
#ifdef SCC_DEBUG_DUMPER
    dump_module_tree(*top_module);
#endif
    infer_implicit_ports(*top_module);
    if(format == hierarchy_dumper::ELKT) {
        e << "algorithm: org.eclipse.elk.layered\n";
        e << "edgeRouting: ORTHOGONAL\n";
        generate_elk(e, *top_module);
        SCCINFO() << "SystemC Structure Dumped to ELK file";
    } else {
        OStreamWrapper stream(e);
        writer_type writer(stream);
        writer.StartObject();
        {
            auto elems = util::split(sc_core::sc_argv()[0], '/');
            writer.Key("id");
            writer.String("0");
            writer.Key("labels");
            writer.StartArray();
            {
                writer.StartObject();
                {
                    writer.Key("text");
                    writer.String(elems[elems.size() - 1].c_str());
                }
                writer.EndObject();
            }
            writer.EndArray();
            writer.Key("layoutOptions");
            writer.StartObject();
            {
                writer.Key("algorithm");
                writer.String("layered");
            }
            writer.EndObject();
            writer.Key("children");
            writer.StartArray();
            { generate_mod_json(writer, format, *top_module); }
            writer.EndArray();
            writer.Key("edges");
            writer.StartArray();
            writer.EndArray();
            if(format == hierarchy_dumper::D3JSON) {
                writer.Key("hwMeta");
                writer.StartObject();
                {
                    writer.Key("cls");
                    writer.Null();
                    writer.Key("maxId");
                    writer.Uint(65536);
                    writer.Key("name");
                    writer.String(elems[elems.size() - 1].c_str());
                }
                writer.EndObject();
                writer.Key("properties");
                writer.StartObject();
                {
                    writer.Key("org.eclipse.elk.layered.mergeEdges");
                    writer.Uint(1);
                    writer.Key("org.eclipse.elk.portConstraints");
                    writer.String("FIXED_ORDER");
                }
                writer.EndObject();
            }
        }
        writer.EndObject();
        SCCINFO() << "SystemC Structure Dumped to JSON file";
    }
}
} // namespace

// NOLINTNEXTLINE(modernize-pass-by-value) -- Preserve the exported constructor signature.
hierarchy_dumper::hierarchy_dumper(const std::string& filename, file_type format)
: sc_core::sc_module(sc_core::sc_module_name("$$$hierarchy_dumper$$$"))
, dump_hier_file_name{filename}
, dump_format{format} {}

hierarchy_dumper::~hierarchy_dumper() = default;

void hierarchy_dumper::start_of_simulation() {
    if(dump_hier_file_name.size()) {
        std::ofstream of{dump_hier_file_name};
        if(of.is_open()) {
            std::vector<sc_core::sc_object*> top_objects;
            if(top_object)
                top_objects.push_back(top_object);
            dump_structure(of, dump_format, top_objects);
        }
    }
}
} // namespace scc
