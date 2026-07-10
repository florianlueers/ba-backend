#pragma once

// =====================================================================
// DDCompute.hpp — Builds a decision diagram from a JSON AST (produced
//                 by the frontend's Peggy parser) and serialises it
//                 as DOT + stats JSON.
//
// No backend parser needed — the frontend validates and parses the
// formula, then sends the AST directly.
//
// Supported DD types (diagramType, matching the frontend):
//   0 = BDD   (boolean,    Shannon)
//   1 = ADD   (arithmetic, Shannon,  int32 terminals)
//   2 = BHD   (boolean,    Shannon,  expansion nodes)
//   3 = BMD   (arithmetic, positive Davio)
//   4 = KFDD  (boolean,    per-variable S / pD / nD)
//   5 = PHDD  (arithmetic, per-variable pD / S)
// =====================================================================

#include <freddy/dd/add.hpp>
#include <freddy/dd/bdd.hpp>
#include <freddy/dd/bhd.hpp>
#include <freddy/dd/bmd.hpp>
#include <freddy/dd/kfdd.hpp>
#include <freddy/dd/phdd.hpp>

#include <json/json.h>

#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dd
{

// ─── Variable specification from the frontend ────

struct VarSpec
{
    std::string label;
    int expansion;  // 0 = S, 1 = pD, 2 = nD
};

inline auto toExpansion(int z) -> freddy::expansion
{
    switch (z)
    {
        case 1:
            return freddy::expansion::pD;
        case 2:
            return freddy::expansion::nD;
        default:
            return freddy::expansion::S;
    }
}

// ─── JSON AST → DD  (generic template) ──────────
//
// Walks the AST that the frontend's Peggy parser produced.
//
// AST node shapes:
//   { type:"var",    name:"x1" }
//   { type:"bool",   value:true/false }
//   { type:"number", value:42.0 }
//   { type:"not",    value:<node> }
//   { type:"or"|"xor"|"and"|"mul",  left:<node>, rights:[<node>, ...] }
//   { type:"addsub",                left:<node>, rights:[{op:"+"/"-", expr:<node>}, ...] }

template <typename DD, typename Manager>
auto buildFromAST(Manager& mgr, Json::Value const& ast, std::unordered_map<std::string, DD>& vars) -> DD
{
    auto const type = ast["type"].asString();

    // ── Terminals ──

    if (type == "var")
    {
        auto const& name = ast["name"].asString();
        auto it = vars.find(name);
        if (it == vars.end())
            throw std::runtime_error("Unknown variable: " + name);
        return it->second;
    }

    if (type == "bool")
    {
        return ast["value"].asBool() ? mgr.one() : mgr.zero();
    }

    if (type == "number")
    {
        if constexpr (std::is_same_v<DD, freddy::bmd>)
            return mgr.constant(freddy::bmd_int(static_cast<std::int64_t>(ast["value"].asDouble())));
        else if constexpr (std::is_same_v<DD, freddy::add<std::int32_t>>)
            return mgr.constant(static_cast<std::int32_t>(ast["value"].asDouble()));
        else if constexpr (std::is_same_v<DD, freddy::phdd>)
            return mgr.constant(ast["value"].asDouble());
        else
        {
            auto v = static_cast<std::int64_t>(ast["value"].asDouble());
            if (v == 0)
                return mgr.zero();
            if (v == 1)
                return mgr.one();
            throw std::runtime_error("Only constants 0 and 1 are supported for this diagram type");
        }
    }

    // ── Unary ──

    if (type == "not")
    {
        return ~buildFromAST<DD>(mgr, ast["value"], vars);
    }

    // ── Binary with uniform operator (left + rights[]) ──

    if (type == "and" || type == "or" || type == "xor")
    {
        auto result = buildFromAST<DD>(mgr, ast["left"], vars);
        for (auto const& r : ast["rights"])
        {
            auto rhs = buildFromAST<DD>(mgr, r, vars);
            if (type == "and")
                result &= rhs;
            else if (type == "or")
                result |= rhs;
            else
                result ^= rhs;
        }
        return result;
    }

    if (type == "mul")
    {
        if constexpr (std::is_same_v<DD, freddy::bmd> || std::is_same_v<DD, freddy::add<std::int32_t>> ||
                      std::is_same_v<DD, freddy::phdd>)
        {
            auto result = buildFromAST<DD>(mgr, ast["left"], vars);
            for (auto const& r : ast["rights"])
            {
                auto rhs = buildFromAST<DD>(mgr, r, vars);
                result *= rhs;
            }
            return result;
        }
        else
            throw std::runtime_error("Operator * is not supported for this diagram type");
    }

    // ── addsub: rights are [{op:"+"/"-", expr:<node>}, ...] ──

    if (type == "addsub")
    {
        if constexpr (std::is_same_v<DD, freddy::bmd> || std::is_same_v<DD, freddy::add<std::int32_t>> ||
                      std::is_same_v<DD, freddy::phdd>)
        {
            auto result = buildFromAST<DD>(mgr, ast["left"], vars);
            for (auto const& r : ast["rights"])
            {
                auto rhs = buildFromAST<DD>(mgr, r["expr"], vars);
                if (r["op"].asString() == "-")
                    result -= rhs;
                else
                    result += rhs;
            }
            return result;
        }
        else
            throw std::runtime_error("Arithmetic operators are not supported for this diagram type");
    }

    throw std::runtime_error("Unknown AST node type: " + type);
}

// ─── Variable swap calculation ───────────────────
//
// Computes the sequence of pairwise swaps needed to go
// from initialOrder to finalOrder (same logic as the frontend).

inline auto calculateSwaps(std::vector<VarSpec> const& initial, std::vector<VarSpec> const& final_order)
    -> std::vector<std::pair<int, int>>
{
    std::vector<std::pair<int, int>> swaps;
    auto arr = initial;
    for (std::size_t i = 0; i < arr.size(); ++i)
    {
        if (arr[i].label != final_order[i].label)
        {
            for (std::size_t j = i + 1; j < arr.size(); ++j)
            {
                if (arr[j].label == final_order[i].label)
                {
                    std::swap(arr[i], arr[j]);
                    swaps.emplace_back(static_cast<int>(i), static_cast<int>(j));
                    break;
                }
            }
        }
    }
    return swaps;
}

// ─── DD → JSON  (DOT string + statistics) ───────

template <typename DD, typename Manager>
auto serialize(DD& result, Manager& mgr) -> Json::Value
{
    mgr.gc();

    std::ostringstream dot;
    result.dump_dot(dot);

    Json::Value stats;
    stats["varCount"] = static_cast<Json::UInt64>(mgr.var_count());
    stats["constCount"] = static_cast<Json::UInt64>(mgr.const_count());
    stats["size"] = static_cast<Json::UInt64>(result.size());
    stats["edgeCount"] = static_cast<Json::UInt64>(mgr.edge_count());
    stats["depth"] = static_cast<Json::UInt64>(result.depth());
    stats["pathCount"] = result.path_count();

    Json::Value out;
    out["status"] = "ok";
    out["dot"] = dot.str();
    out["stats"] = stats;
    return out;
}

// ─── Per-DD-type compute functions ───────────────
//
// Each function:
//   1. Creates the appropriate manager
//   2. Creates variables in initialHierarchy order
//   3. Builds the DD from the AST
//   4. Applies variable swaps (initial → final order)
//   5. Runs GC + serialises the result

inline auto computeBDD(Json::Value const& ast, std::vector<VarSpec> const& initial,
                       std::vector<std::pair<int, int>> const& swaps) -> Json::Value
{
    freddy::bdd_manager mgr;
    std::unordered_map<std::string, freddy::bdd> vars;
    for (auto const& s : initial)
        vars[s.label] = mgr.var(s.label);

    auto dd = buildFromAST<freddy::bdd>(mgr, ast, vars);
    for (auto const& [a, b] : swaps)
        mgr.swap(a, b);
    return serialize(dd, mgr);
}

inline auto computeADD(Json::Value const& ast, std::vector<VarSpec> const& initial,
                       std::vector<std::pair<int, int>> const& swaps) -> Json::Value
{
    freddy::add_manager<std::int32_t> mgr;
    std::unordered_map<std::string, freddy::add<std::int32_t>> vars;
    for (auto const& s : initial)
        vars[s.label] = mgr.var(s.label);

    auto dd = buildFromAST<freddy::add<std::int32_t>>(mgr, ast, vars);
    for (auto const& [a, b] : swaps)
        mgr.swap(a, b);
    return serialize(dd, mgr);
}

inline auto computeBHD(Json::Value const& ast, std::vector<VarSpec> const& initial,
                       std::vector<std::pair<int, int>> const& swaps) -> Json::Value
{
    freddy::bhd_manager mgr;
    std::unordered_map<std::string, freddy::bhd> vars;
    for (auto const& s : initial)
        vars[s.label] = mgr.var(s.label);

    // Special BHD variable "e" → expansion terminal node
    vars["e"] = mgr.exp();

    auto dd = buildFromAST<freddy::bhd>(mgr, ast, vars);
    for (auto const& [a, b] : swaps)
        mgr.swap(a, b);
    return serialize(dd, mgr);
}

inline auto computeBMD(Json::Value const& ast, std::vector<VarSpec> const& initial,
                       std::vector<std::pair<int, int>> const& swaps) -> Json::Value
{
    freddy::bmd_manager mgr;
    std::unordered_map<std::string, freddy::bmd> vars;
    for (auto const& s : initial)
        vars[s.label] = mgr.var(s.label);

    auto dd = buildFromAST<freddy::bmd>(mgr, ast, vars);
    for (auto const& [a, b] : swaps)
        mgr.swap(a, b);
    return serialize(dd, mgr);
}

inline auto computeKFDD(Json::Value const& ast, std::vector<VarSpec> const& initial,
                        std::vector<std::pair<int, int>> const& swaps) -> Json::Value
{
    freddy::kfdd_manager mgr;
    std::unordered_map<std::string, freddy::kfdd> vars;
    for (auto const& s : initial)
        vars[s.label] = mgr.var(toExpansion(s.expansion), s.label);

    auto dd = buildFromAST<freddy::kfdd>(mgr, ast, vars);
    for (auto const& [a, b] : swaps)
        mgr.swap(a, b);
    return serialize(dd, mgr);
}

inline auto computePHDD(Json::Value const& ast, std::vector<VarSpec> const& initial,
                        std::vector<std::pair<int, int>> const& swaps) -> Json::Value
{
    freddy::phdd_manager mgr;
    std::unordered_map<std::string, freddy::phdd> vars;
    for (auto const& s : initial)
        vars[s.label] = mgr.var(toExpansion(s.expansion), s.label);

    auto dd = buildFromAST<freddy::phdd>(mgr, ast, vars);
    for (auto const& [a, b] : swaps)
        mgr.swap(a, b);
    return serialize(dd, mgr);
}

// ─── Main dispatch (called by the controller) ───

inline auto compute(int diagramType, Json::Value const& ast, std::vector<VarSpec> const& initial,
                    std::vector<VarSpec> const& final_order) -> Json::Value
{
    auto swaps = calculateSwaps(initial, final_order);

    switch (diagramType)
    {
        case 0:
            return computeBDD(ast, initial, swaps);
        case 1:
            return computeADD(ast, initial, swaps);
        case 2:
            return computeBHD(ast, initial, swaps);
        case 3:
            return computeBMD(ast, initial, swaps);
        case 4:
            return computeKFDD(ast, initial, swaps);
        case 5:
            return computePHDD(ast, initial, swaps);
        default:
            throw std::runtime_error("Unknown diagram type: " + std::to_string(diagramType));
    }
}

}  // namespace dd
