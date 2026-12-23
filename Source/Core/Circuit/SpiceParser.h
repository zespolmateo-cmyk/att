// Mateo Engineering Studio Pro - SPICE netlist import
// Supported: R C L K V I D Q J M, X (built-in tubes 12AX7/12AU7/12AT7/EF86, op-amps, .subckt instances),
// .model (D NPN PNP NJF PJF NMOS PMOS), .subckt/.ends with parameters, .param, {expressions},
// .op .tran .ac .temp .probe/.print .end. Parts from the manufacturer library (ModelLibrary.h) and the
// user library (Component Designer) are pulled in automatically when a netlist uses their names.
// Mateo extensions: C ... ESR= RLEAK= DA= TOL=  |  R ... TC1= TOL=  |  L ... R=
#pragma once

#include "Circuit.h"
#include <string>
#include <vector>

namespace mateo::circuit
{

struct ParseResult
{
    bool ok = false;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    std::vector<std::string> probes;
};

class SpiceParser
{
public:
    static ParseResult parse (const std::string& text, Circuit& out);
    static bool parseValue (const std::string& token, double& value);
    // user library (.model lines and .subckt blocks saved from the Component Designer); thread safe
    static void setUserLibrary (const std::string& text);
    static std::string userLibrary();
};

} // namespace mateo::circuit
