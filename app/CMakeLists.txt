# 界面程序，Windows 和安卓共用。只通过 core/model_loader.h、core/model_cache.h 和 core/mesh_data.h 使用内核
find_package(Qt6 6.12 REQUIRED COMPONENTS Quick GuiPrivate ShaderTools)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(step_viewer main.cpp)
qt_add_qml_module(step_viewer
    URI StepViewer
    VERSION 1.0
    QML_FILES qml/Main.qml
    SOURCES
        model_renderer.cpp model_renderer.h
        model_viewport_item.cpp model_viewport_item.h
        power_throttling.h
        step_document.cpp step_document.h
        viewport_camera.cpp viewport_camera.h)
if(WIN32)
    target_sources(step_viewer PRIVATE power_throttling_windows.cpp)
endif()
qt_add_shaders(step_viewer "model_shaders" PREFIX "/" FILES shaders/model.vert shaders/model.frag)

target_include_directories(step_viewer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(step_viewer PRIVATE step_core Qt6::Quick Qt6::GuiPrivate)

set_target_properties(step_viewer PROPERTIES
    WIN32_EXECUTABLE TRUE
    QT_ANDROID_PACKAGE_NAME "local.stepviewer.app"
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")

# cmake --install 得到可直接运行的文件夹，位置由预设里的 CMAKE_INSTALL_PREFIX 指定；安卓的交付物是 apk 目标生成的安装包
if(WIN32)
    install(TARGETS step_viewer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    qt_generate_deploy_qml_app_script(TARGET step_viewer OUTPUT_SCRIPT deploy_script)
    install(SCRIPT ${deploy_script})
endif()
