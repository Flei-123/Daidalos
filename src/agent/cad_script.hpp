// Runs a JavaScript file with kit.cad bound to the CAD kernel.
#ifndef DAI_AGENT_CAD_SCRIPT_HPP
#define DAI_AGENT_CAD_SCRIPT_HPP

#include "dai_json_write.hpp"

#include <map>
#include <string>

namespace daiagent {

/* `overrides` win over every part's own parameters; save() writes below `folder`.
 * `parts` receives one report per measure() and save() of the script. */
bool run_cad_script(const std::string &code, const std::string &name, const std::string &folder,
                    const std::map<std::string, double> &overrides, daijson::Json &parts, std::string *error);

}  // namespace daiagent

#endif
