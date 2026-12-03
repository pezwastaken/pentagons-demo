#pragma once

struct Check {
    CfgNodeId cfg_node;
    CFGExpr expr;
};

std::vector<Check> find_array_access_checks(CFG& cfg);

