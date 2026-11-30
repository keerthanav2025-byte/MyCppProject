include("D:/EVARA/EVARA/build/Desktop_Qt_6_12_0_MinGW_64_bit_Debug/.qt/QtDeploySupport.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/EVARA-plugins.cmake" OPTIONAL)
set(__QT_DEPLOY_I18N_CATALOGS "qtbase")

qt6_deploy_runtime_dependencies(
    EXECUTABLE "D:/EVARA/EVARA/build/Desktop_Qt_6_12_0_MinGW_64_bit_Debug/EVARA.exe"
    GENERATE_QT_CONF
)
