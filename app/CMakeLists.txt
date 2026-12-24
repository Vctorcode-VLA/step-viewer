# 界面程序，Windows 和安卓共用。只通过 core/model_loader.h（连同它包含的 core/mesh_data.h、
# core/part_geometry.h）、core/model_cache.h、core/model_picking.h 和 core/measurement.h 使用内核，
# 文件库的存取在 library/ 里
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(step_viewer main.cpp)
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(step_viewer
    URI StepViewer
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/ActionButton.qml
        qml/AppDialog.qml
        qml/AppIcon.qml
        qml/AppText.qml
        qml/AssemblyPanel.qml
        qml/AssemblyTreeRow.qml
        qml/ConfirmDialog.qml
        qml/DataDirectoryPicker.qml
        qml/DropHint.qml
        qml/DropShadow.qml
        qml/EmptyState.qml
        qml/FileCard.qml
        qml/FileListRow.qml
        qml/FileNameLabel.qml
        qml/FolderNameDialog.qml
        qml/FolderTile.qml
        qml/IconButton.qml
        qml/InputField.qml
        qml/IsolateBar.qml
        qml/LibraryContent.qml
        qml/LibraryPage.qml
        qml/LibraryToolbar.qml
        qml/LoadingCard.qml
        qml/MeasureOverlay.qml
        qml/MeasurePanel.qml
        qml/MenuEntry.qml
        qml/MenuRule.qml
        qml/MessageBanner.qml
        qml/MoveDialog.qml
        qml/PopupMenu.qml
        qml/PositionSlider.qml
        qml/RenameField.qml
        qml/ScrollThumb.qml
        qml/SearchBox.qml
        qml/SectionBar.qml
        qml/SegmentedControl.qml
        qml/SettingsDialog.qml
        qml/SideBar.qml
        qml/SideItem.qml
        qml/ThinProgressBar.qml
        qml/UnavailablePage.qml
        qml/UsageBar.qml
        qml/ViewerPage.qml
        qml/ViewHud.qml
    SOURCES
        app_settings.cpp app_settings.h
        assembly_state.cpp assembly_state.h
        assembly_tree.cpp assembly_tree.h
        file_library.cpp file_library.h
        library_list_models.cpp library_list_models.h
        measure_tool.cpp measure_tool.h
        model_renderer.cpp model_renderer.h
        model_viewport_item.cpp model_viewport_item.h
        part_palette.cpp part_palette.h
        power_throttling.h
        step_document.cpp step_document.h
        viewport_camera.cpp viewport_camera.h
        window_caption.h)
if(WIN32)
    target_sources(step_viewer PRIVATE power_throttling_windows.cpp window_caption_windows.cpp)
    target_link_libraries(step_viewer PRIVATE dwmapi)
endif()
qt_add_shaders(step_viewer "model_shaders" PREFIX "/" FILES
    shaders/model.vert shaders/model.frag shaders/cap.vert)

target_include_directories(step_viewer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(step_viewer PRIVATE step_core step_library Qt6::Quick Qt6::GuiPrivate)

set_target_properties(step_viewer PROPERTIES
    WIN32_EXECUTABLE TRUE
    QT_ANDROID_PACKAGE_NAME "local.stepviewer.app"
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")

# cmake --install 得到可直接运行的文件夹，位置由预设里的 CMAKE_INSTALL_PREFIX 指定；安卓的交付物是 apk 目标生成的安装包
if(WIN32)
    install(TARGETS step_viewer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    # 文件库只用 SQLite，其他数据库的驱动不带
    qt_generate_deploy_qml_app_script(TARGET step_viewer OUTPUT_SCRIPT deploy_script
        EXCLUDE_PLUGINS qsqlibase qsqlmimer qsqloci qsqlodbc qsqlpsql)
    install(SCRIPT ${deploy_script})
endif()
