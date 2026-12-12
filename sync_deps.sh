#!/bin/bash
cd $(dirname $0)

PROJECT_DIR=$PWD

./install_tools.sh

if [ ! $(which depctl) ]; then
  echo "depctl not found. Trying to install..."
  brew install 0x1306a94/tap/depctl > /dev/null
else
  brew upgrade 0x1306a94/tap/depctl > /dev/null
fi

depctl --skip-paths third_party/tgfx/third_party/shaderc,third_party/tgfx/third_party/shaderc/third_party/glslang,third_party/tgfx/third_party/shaderc/third_party/spirv-tools,third_party/tgfx/third_party/tint || exit 1
