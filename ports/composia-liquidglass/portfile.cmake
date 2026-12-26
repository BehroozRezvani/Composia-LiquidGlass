vcpkg_check_linkage(ONLY_STATIC_LIBRARY)
vcpkg_from_git(OUT_SOURCE_PATH source
    URL https://github.com/BehroozRezvani/Composia-LiquidGlass.git
    REF 3e385a3c55167b608a88ced4b84e3b2f46d7c674)

find_program(clang_cl clang-cl HINTS "$ENV{VSINSTALLDIR}/VC/Tools/Llvm/x64/bin" "$ENV{ProgramFiles}/LLVM/bin" REQUIRED)
vcpkg_cmake_configure(SOURCE_PATH "${source}"
    OPTIONS "-DCMAKE_CXX_COMPILER=${clang_cl}" -DCMAKE_REQUIRE_FIND_PACKAGE_Composia=ON
        -DCMAKE_UNITY_BUILD=ON -DCMAKE_UNITY_BUILD_BATCH_SIZE=16
        -DCOMPOSIA_LIQUIDGLASS_INSTALL=ON -DGLASS_GALLERY=OFF -DGLASS_TESTS=OFF)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME ComposiaLiquidGlass CONFIG_PATH lib/cmake/ComposiaLiquidGlass)
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")
vcpkg_install_copyright(FILE_LIST "${source}/LICENSE" "${source}/THIRD_PARTY_NOTICES.md")
