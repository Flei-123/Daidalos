// What the agent tool says about a built CAD part.
#ifndef DAI_AGENT_CAD_REPORT_HPP
#define DAI_AGENT_CAD_REPORT_HPP

#include "cad/assembly.hpp"
#include "dai_json_write.hpp"

#include <map>
#include <string>
#include <vector>

namespace daiagent {

/* Numbers of a JSON object, by name; false when a member is not a number. */
bool number_members(const daijson::Value *object, std::map<std::string, double> &out);

daijson::Json part_report(const daicad::Part &part, const std::vector<std::string> &files);

/* `overlaps_above`: also lists pairs sharing more than that many mm^3; null = not asked. */
daijson::Json assembly_report(const daicad::Assembly &assembly, const double *overlaps_above, const std::vector<std::string> &files);

}  // namespace daiagent

#endif
