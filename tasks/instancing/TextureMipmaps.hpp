#pragma once

#include <etna/Image.hpp>
#include <etna/OneShotCmdMgr.hpp>

void generate_mipmaps(etna::Image& image, etna::OneShotCmdMgr& command_manager);
