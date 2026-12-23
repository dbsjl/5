# The pinned Tilefinch runtime is built with our native C/C++ app.
# Enable C++ before native.cmake registers the GE renderer and WiliMini presenter.
enable_language(CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
include("${CMAKE_CURRENT_LIST_DIR}/native/native.cmake")
