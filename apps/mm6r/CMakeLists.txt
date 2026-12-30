add_executable(mm6r main.cpp)
target_link_libraries(mm6r PRIVATE mm6r::options mm6r::app)
if(APPLE)
    # The app links its Conan dependencies statically. Leave the developer's
    # Conan cache out of the Mach-O load commands.
    set_target_properties(mm6r PROPERTIES SKIP_BUILD_RPATH ON)
endif()
if(MSVC)
    # A program of windows: a double click opens no console (the log goes
    # into mm6r.log; a terminal it is started from, or --console, shows it,
    # platform/crash.h). main() stays the entry. The linker's own manifest
    # asks for no rights of an administrator (asInvoker), so Windows never
    # asks the player for them and redirects no writes (places.h).
    target_link_options(mm6r PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    # Release: mm6r.pdb beside the program, the optimizations as without it
    # (/OPT), and only its name in the program, no path of the machine.
    # Players never get it (scripts/package.py, docs/en/release.md).
    target_link_options(mm6r PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%>)
endif()
