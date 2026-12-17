#ifndef _common_func_hppp_
#define _common_func_hppp_
#include <iostream>


#include "NativeBuildIdentity.hpp"
#ifndef GIT_COMMIT_HASH
#define GIT_COMMIT_HASH "0000000" // 0000000 means uninitialized
#endif
// #define SLIC3R_RC_VERSION "01.10.01.50"
#define ORCA_CHECK_GCODE_PLACEHOLDERS 0

namespace common 
{
	std::string get_pc_name();


	std::string get_profile_version();

	std::string getMachineId();

	std::string getLocalArea();

	std::string getLanguage();

    } // namespace common

#endif
