#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#endif
#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <factory.h>
#include <fstream>
#include <rapidjson/document.h>
#include <rapidjson/istreamwrapper.h>
#include <scc/hierarchy_dumper.h>
#include <set>
#include <string>
#include <tlm/scc/initiator_mixin.h>
#include <tlm/scc/target_mixin.h>
#include <tuple>

namespace {
constexpr unsigned BUSWIDTH = 64;
constexpr const char* dump_file = "hierarchy.d3.json";

struct source_child : sc_core::sc_module {
    tlm::scc::initiator_mixin<tlm::tlm_initiator_socket<BUSWIDTH>> to_tgt_sub_mod{"to_tgt_sub_mod"};

    explicit source_child(sc_core::sc_module_name name)
    : sc_core::sc_module(name) {}
};

struct source_module : sc_core::sc_module {
    tlm::tlm_initiator_socket<BUSWIDTH> to_tgt_sub_mod0{"to_tgt_sub_mod0"};
    tlm::tlm_initiator_socket<BUSWIDTH> to_tgt_sub_mod1{"to_tgt_sub_mod1"};
    source_child src_sub_mod0{"src_sub_mod0"};
    source_child src_sub_mod1{"src_sub_mod1"};

    explicit source_module(sc_core::sc_module_name name)
    : sc_core::sc_module(name) {
        src_sub_mod0.to_tgt_sub_mod.bind(to_tgt_sub_mod0);
        src_sub_mod1.to_tgt_sub_mod.bind(to_tgt_sub_mod1);
    }
};

struct target_child : sc_core::sc_module {
    tlm::scc::target_mixin<tlm::tlm_target_socket<BUSWIDTH>> from_src_sub_mod0{"from_src_sub_mod0"};
    tlm::scc::target_mixin<tlm::tlm_target_socket<BUSWIDTH>> from_src_sub_mod1{"from_src_sub_mod1"};

    explicit target_child(sc_core::sc_module_name name)
    : sc_core::sc_module(name) {}
};

struct target_module : sc_core::sc_module {
    tlm::tlm_target_socket<BUSWIDTH> from_src_sub_mod0{"from_src_sub_mod0"};
    tlm::tlm_target_socket<BUSWIDTH> from_src_sub_mod1{"from_src_sub_mod1"};
    target_child tgt_sub_mod{"tgt_sub_mod"};

    explicit target_module(sc_core::sc_module_name name)
    : sc_core::sc_module(name) {
        from_src_sub_mod0.bind(tgt_sub_mod.from_src_sub_mod0);
        from_src_sub_mod1.bind(tgt_sub_mod.from_src_sub_mod1);
    }
};

// Keep src_mod and tgt_mod at the SystemC top level, without a wrapper module.
struct testbench {
    source_module src_mod{"src_mod"};
    target_module tgt_mod{"tgt_mod"};
    scc::hierarchy_dumper dumper{dump_file, scc::hierarchy_dumper::D3JSON};

    testbench() {
        // A missing dump callback must not leave a previous run's output passing the test.
        std::remove(dump_file);
        src_mod.to_tgt_sub_mod0.bind(tgt_mod.from_src_sub_mod0);
        src_mod.to_tgt_sub_mod1.bind(tgt_mod.from_src_sub_mod1);
    }
};

factory::add<testbench> registration;

using json = rapidjson::Value;

const json& array_member(const json& object, const char* name) {
    REQUIRE(object.IsObject());
    REQUIRE(object.HasMember(name));
    REQUIRE(object[name].IsArray());
    return object[name];
}

std::string string_member(const json& object, const char* name) {
    REQUIRE(object.IsObject());
    REQUIRE(object.HasMember(name));
    REQUIRE(object[name].IsString());
    return object[name].GetString();
}

const json& named(const json& objects, const char* name) {
    for(const auto& object : objects.GetArray()) {
        REQUIRE(object.HasMember("hwMeta"));
        if(string_member(object["hwMeta"], "name") == name)
            return object;
    }
    FAIL("Missing hierarchy object: " << name);
    return objects; // Unreachable after the fatal assertion.
}

const json& port(const json& module, const char* name, const char* direction) {
    const auto& result = named(array_member(module, "ports"), name);
    REQUIRE(string_member(result, "direction") == direction);
    return result;
}

using edge = std::tuple<std::string, std::string, std::string, std::string>;

edge connection(const json& source, const json& source_port, const json& target, const json& target_port) {
    return {string_member(source, "id"), string_member(source_port, "id"), string_member(target, "id"), string_member(target_port, "id")};
}

void check_edges(const json& module, const char* key, const std::set<edge>& expected) {
    const auto& edges = array_member(module, key);
    std::set<edge> actual;
    for(const auto& item : edges.GetArray())
        actual.emplace(string_member(item, "source"), string_member(item, "sourcePort"), string_member(item, "target"),
                       string_member(item, "targetPort"));
    REQUIRE(edges.Size() == expected.size());
    REQUIRE(actual == expected);
}
} // namespace

TEST_CASE("hierarchy dumper preserves hierarchical TLM socket connections", "[SCC][hierarchy_dumper]") {
    std::ifstream input(dump_file);
    REQUIRE(input.is_open());
    rapidjson::IStreamWrapper stream(input);
    rapidjson::Document document;
    document.ParseStream(stream);
    REQUIRE_FALSE(document.HasParseError());

    const auto& roots = array_member(document, "children");
    REQUIRE(roots.Size() == 1);
    const auto& root = named(roots, "sc_main");
    const auto& modules = array_member(root, "children");
    REQUIRE(modules.Size() == 2);
    const auto& source = named(modules, "src_mod");
    const auto& target = named(modules, "tgt_mod");
    const auto& source_children = array_member(source, "_children");
    const auto& target_children = array_member(target, "_children");
    REQUIRE(source_children.Size() == 2);
    REQUIRE(target_children.Size() == 1);
    const auto& source0 = named(source_children, "src_sub_mod0");
    const auto& source1 = named(source_children, "src_sub_mod1");
    const auto& target_child = named(target_children, "tgt_sub_mod");

    REQUIRE(array_member(root, "ports").Empty());
    REQUIRE(array_member(source, "ports").Size() == 2);
    REQUIRE(array_member(target, "ports").Size() == 2);
    REQUIRE(array_member(source0, "ports").Size() == 1);
    REQUIRE(array_member(source1, "ports").Size() == 1);
    REQUIRE(array_member(target_child, "ports").Size() == 2);

    std::set<std::string> ids;
    for(const auto* module : {&root, &source, &target, &source0, &source1, &target_child}) {
        REQUIRE(ids.insert(string_member(*module, "id")).second);
        for(const auto& socket : array_member(*module, "ports").GetArray())
            REQUIRE(ids.insert(string_member(socket, "id")).second);
    }

    const auto& source_port0 = port(source, "to_tgt_sub_mod0", "OUTPUT");
    const auto& source_port1 = port(source, "to_tgt_sub_mod1", "OUTPUT");
    const auto& target_port0 = port(target, "from_src_sub_mod0", "INPUT");
    const auto& target_port1 = port(target, "from_src_sub_mod1", "INPUT");
    const auto& child_source_port0 = port(source0, "to_tgt_sub_mod", "OUTPUT");
    const auto& child_source_port1 = port(source1, "to_tgt_sub_mod", "OUTPUT");
    const auto& child_target_port0 = port(target_child, "from_src_sub_mod0", "INPUT");
    const auto& child_target_port1 = port(target_child, "from_src_sub_mod1", "INPUT");

    check_edges(root, "edges",
                {connection(source, source_port0, target, target_port0), connection(source, source_port1, target, target_port1)});
    // The dumper represents parent/child connections with the parent as source.
    check_edges(
        source, "_edges",
        {connection(source, source_port0, source0, child_source_port0), connection(source, source_port1, source1, child_source_port1)});
    check_edges(target, "_edges",
                {connection(target, target_port0, target_child, child_target_port0),
                 connection(target, target_port1, target_child, child_target_port1)});
    for(const auto* leaf : {&source0, &source1, &target_child}) {
        REQUIRE(array_member(*leaf, "_children").Empty());
        check_edges(*leaf, "_edges", {});
    }
    check_edges(document, "edges", {});
}
