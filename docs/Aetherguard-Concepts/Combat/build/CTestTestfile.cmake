# CMake generated Testfile for 
# Source directory: D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat
# Build directory: D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
if(CTEST_CONFIGURATION_TYPE MATCHES "^([Dd][Ee][Bb][Uu][Gg])$")
  add_test("aetherguard_combat_check" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/Debug/aetherguard_combat_check.exe" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/Movesets")
  set_tests_properties("aetherguard_combat_check" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/Debug/aetherguard_combat_check.exe" _BACKTRACE_TRIPLES "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;11;add_test;D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
  add_test("aetherguard_combat_check" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/Release/aetherguard_combat_check.exe" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/Movesets")
  set_tests_properties("aetherguard_combat_check" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/Release/aetherguard_combat_check.exe" _BACKTRACE_TRIPLES "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;11;add_test;D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Mm][Ii][Nn][Ss][Ii][Zz][Ee][Rr][Ee][Ll])$")
  add_test("aetherguard_combat_check" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/MinSizeRel/aetherguard_combat_check.exe" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/Movesets")
  set_tests_properties("aetherguard_combat_check" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/MinSizeRel/aetherguard_combat_check.exe" _BACKTRACE_TRIPLES "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;11;add_test;D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;0;")
elseif(CTEST_CONFIGURATION_TYPE MATCHES "^([Rr][Ee][Ll][Ww][Ii][Tt][Hh][Dd][Ee][Bb][Ii][Nn][Ff][Oo])$")
  add_test("aetherguard_combat_check" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/RelWithDebInfo/aetherguard_combat_check.exe" "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/Movesets")
  set_tests_properties("aetherguard_combat_check" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/build/RelWithDebInfo/aetherguard_combat_check.exe" _BACKTRACE_TRIPLES "D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;11;add_test;D:/games/Steam/steamapps/common/Starfield/Build/Aetherguard-Concepts/Combat/CMakeLists.txt;0;")
else()
  add_test("aetherguard_combat_check" NOT_AVAILABLE)
endif()
