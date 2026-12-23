# The pinned Tilefinch runtime is built with our native C/C++ app.
# Enable C++ before native.cmake registers the GE renderer and WiliMini presenter.
enable_language(CXX)
include("${CMAKE_CURRENT_LIST_DIR}/native/native.cmake")
