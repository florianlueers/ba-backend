// =====================================================================
// FormulaCtrl.cc — Drogon controller for direct FrEDDY integration.
//
// Single synchronous endpoint:
//   POST /formula/compute
//     Request:  { ast, diagramType, hierarchy, initialHierarchy, formula, wordLevel }
//     Response: { status, dot, stats, formula, hierarchy, initialHierarchy, diagramType, wordLevel }
//
// The frontend's Peggy parser produces the AST — no backend parser needed.
// Typical response time: 1–5 ms (no compilation, no subprocess).
// =====================================================================

#include "DDCompute.hpp"

#include <drogon/HttpController.h>

using namespace drogon;

// ─── Helpers ─────────────────────────────────────

static auto parseHierarchy(Json::Value const& arr) -> std::vector<dd::VarSpec>
{
    std::vector<dd::VarSpec> result;
    for (auto const& h : arr)
        result.push_back({h["label"].asString(), h["zerlegung"].asInt()});
    return result;
}

static auto serializeHierarchy(std::vector<dd::VarSpec> const& items) -> Json::Value
{
    Json::Value arr(Json::arrayValue);
    for (auto const& h : items)
    {
        Json::Value obj;
        obj["label"] = h.label;
        obj["zerlegung"] = h.expansion;
        arr.append(obj);
    }
    return arr;
}

static auto errorResponse(std::string const& msg, HttpStatusCode code = k400BadRequest) -> HttpResponsePtr
{
    Json::Value out;
    out["status"] = "error";
    out["message"] = msg;
    auto resp = HttpResponse::newHttpJsonResponse(out);
    resp->setStatusCode(code);
    return resp;
}

// ─── Controller ──────────────────────────────────

class FormulaCtrl : public HttpController<FormulaCtrl>
{
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(FormulaCtrl::compute, "/formula/compute", Post);
    METHOD_LIST_END

    void compute(HttpRequestPtr const& req, std::function<void(HttpResponsePtr const&)>&& cb)
    {
        auto json = req->getJsonObject();
        if (!json || !json->isObject())
        {
            cb(errorResponse("Invalid JSON body"));
            return;
        }

        try
        {
            // ── Parse request ──
            auto const& ast = (*json)["ast"];
            if (ast.isNull())
                throw std::runtime_error("Missing 'ast' field");

            auto const diagramType = (*json)["diagramType"].asInt();
            auto const formula = (*json)["formula"].asString();
            auto const wordLevel = (*json)["wordLevel"].asBool();

            auto const initial = parseHierarchy((*json)["initialHierarchy"]);
            auto const final_order = parseHierarchy((*json)["hierarchy"]);

            // ── Compute DD (synchronous, ~1–5 ms) ──
            auto result = dd::compute(diagramType, ast, initial, final_order);

            // ── Attach metadata so the frontend has everything it needs ──
            result["formula"] = formula;
            result["hierarchy"] = serializeHierarchy(final_order);
            result["initialHierarchy"] = serializeHierarchy(initial);
            result["diagramType"] = diagramType;
            result["wordLevel"] = wordLevel;

            cb(HttpResponse::newHttpJsonResponse(result));
        }
        catch (std::exception const& e)
        {
            cb(errorResponse(e.what()));
        }
    }
};
