cmake_minimum_required(VERSION 3.19)
project(EVARA LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

# =====================================================================================
#  1. The core engine (no Qt inside): binary files, indexes, trees, algorithms,
#     database rules, student service, authentication.
# =====================================================================================
set(EVARA_CORE_SOURCES
    core/Records.h        core/Records.cpp
    core/RecordFiles.h    core/RecordFiles.cpp
    core/Indexes.h        core/Indexes.cpp
    core/RecordStore.h
    core/Trees.h          core/Trees.cpp
    core/Algorithms.h     core/Algorithms.cpp
    core/Crypto.h         core/Crypto.cpp
    core/Auth.h           core/Auth.cpp
    core/FileLock.h       core/FileLock.cpp
    core/Database.h       core/Database.cpp
    core/StudentService.h core/StudentService.cpp
)
add_library(evara_core STATIC ${EVARA_CORE_SOURCES})
target_include_directories(evara_core PUBLIC core)

# Helpers used by both windows (tables, buttons, style sheet)
set(EVARA_UI_SHARED gui/UiHelpers.h gui/UiHelpers.cpp)

# =====================================================================================
#  2. EVARA.exe  - the STUDENT PORTAL (no administrator pages inside)
# =====================================================================================
qt_add_executable(EVARA
    WIN32 MACOSX_BUNDLE
    student/student_main.cpp
    student/StudentWindow.h     student/StudentWindow.cpp
    student/StudentPages.h      student/StudentPages.cpp
    student/RegistrationDialog.h student/RegistrationDialog.cpp
    student/TicketWidget.h      student/TicketWidget.cpp
    ${EVARA_UI_SHARED}
)
target_include_directories(EVARA PRIVATE gui student)
target_link_libraries(EVARA PRIVATE evara_core Qt::Core Qt::Widgets)

# =====================================================================================
#  3. EVARA_Admin.exe - the ADMIN PORTAL (password required)
# =====================================================================================
qt_add_executable(EVARA_Admin
    WIN32 MACOSX_BUNDLE
    admin_main.cpp
    mainwindow.h mainwindow.cpp
    gui/Pages.h
    gui/PagesData.cpp
    gui/PagesAccess.cpp
    gui/PagesProcessing.cpp
    gui/PagesPayments.cpp
    gui/PagesInfo.cpp
    gui/AdminLogin.h gui/AdminLogin.cpp
    ${EVARA_UI_SHARED}
)
target_include_directories(EVARA_Admin PRIVATE gui .)
target_link_libraries(EVARA_Admin PRIVATE evara_core Qt::Core Qt::Widgets)

# =====================================================================================
#  4. EVARA_AdminSetup.exe - console tool that sets the administrator password (give it
#     only to the administrator)
# =====================================================================================
add_executable(EVARA_AdminSetup tools/admin_setup.cpp)
target_link_libraries(EVARA_AdminSetup PRIVATE evara_core)
if(MINGW)
    # link the MinGW runtime into the tool so that it also starts from a plain Command Prompt
    target_link_options(EVARA_AdminSetup PRIVATE -static)
endif()

# =====================================================================================
#  5. Optional: automatic tests of the core engine (OFF by default)
# =====================================================================================
option(EVARA_BUILD_TESTS "Build the core engine test program" OFF)
if(EVARA_BUILD_TESTS)
    add_executable(evara_core_tests tests/core_tests.cpp)
    target_link_libraries(evara_core_tests PRIVATE evara_core)
endif()
