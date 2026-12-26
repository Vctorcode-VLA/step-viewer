# 界面程序，Windows 和安卓共用。只通过 core/model_loader.h（连同它包含的 core/mesh_data.h、
# core/part_geometry.h）、core/model_cache.h、core/model_picking.h、core/measurement.h 和 core/part_export.h
# 使用内核，文件库的存取在 library/ 里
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
        qml/AddToZoneMenu.qml
        qml/AppDialog.qml
        qml/AppIcon.qml
        qml/AppText.qml
        qml/AssemblyPanel.qml
        qml/AssemblyTreeRow.qml
        qml/ConfirmDialog.qml
        qml/ControlTip.qml
        qml/DataDirectoryPicker.qml
        qml/DialogButton.qml
        qml/DropHint.qml
        qml/DropShadow.qml
        qml/EmptyState.qml
        qml/FileCard.qml
        qml/FileDragGhost.qml
        qml/FileDragHandler.qml
        qml/FileListRow.qml
        qml/FileNameLabel.qml
        qml/FileSelection.qml
        qml/FolderNameDialog.qml
        qml/FolderTile.qml
        qml/IconButton.qml
        qml/InputField.qml
        qml/IsolateBar.qml
        qml/LibraryContent.qml
        qml/LibraryPage.qml
        qml/LibraryToolbar.qml
        qml/LoadingCard.qml
        qml/MachiningDialogs.qml
        qml/MachiningExportDialog.qml
        qml/MachiningExportProgress.qml
        qml/MachiningItemRow.qml
        qml/MachiningOptionsDialog.qml
        qml/MachiningPanel.qml
        qml/MachiningResultDialog.qml
        qml/MachiningZoneDialog.qml
        qml/MachiningZoneTitle.qml
        qml/MeasureOverlay.qml
        qml/MeasurePanel.qml
        qml/MeasurePickLine.qml
        qml/MeasureResultLine.qml
        qml/MeasureSeparator.qml
        qml/MeasureSourceLine.qml
        qml/MenuEntry.qml
        qml/MenuRule.qml
        qml/MessageBanner.qml
        qml/MoveDialog.qml
        qml/PartAxesOverlay.qml
        qml/HiddenBar.qml
        qml/FileNameDialog.qml
        qml/FolderChip.qml
        qml/PhoneFileCard.qml
        qml/PhoneFileRow.qml
        qml/PhoneLibraryPage.qml
        qml/PhoneSettingsPage.qml
        qml/PhoneMeasureSheet.qml
        qml/PhoneSectionSheet.qml
        qml/PhoneToolButton.qml
        qml/PhoneTopBar.qml
        qml/PhoneTreeSheet.qml
        qml/PhoneViewerPage.qml
        qml/SelectionBar.qml
        qml/ViewDirectionMenu.qml
        qml/PopupMenu.qml
        qml/PositionSlider.qml
        qml/RenameField.qml
        qml/ScrollThumb.qml
        qml/SearchBox.qml
        qml/SectionBar.qml
        qml/SectionPositionField.qml
        qml/SegmentedControl.qml
        qml/SettingsDialog.qml
        qml/SideBar.qml
        qml/SideItem.qml
        qml/SubmenuEntry.qml
        qml/ThinProgressBar.qml
        qml/UnavailablePage.qml
        qml/UsageBar.qml
        qml/ViewerPage.qml
        qml/ViewHud.qml
    SOURCES
        app_settings.cpp app_settings.h
        assembly_state.cpp assembly_state.h
        assembly_tree.cpp assembly_tree.h
        external_file_opener.cpp external_file_opener.h
        file_library.cpp file_library.h
        library_list_models.cpp library_list_models.h
        machining_zones.cpp machining_zones.h
        measure_tool.cpp measure_tool.h
        model_renderer.cpp model_renderer.h
        model_viewport_item.cpp model_viewport_item.h
        parse_stats.cpp parse_stats.h
        part_axes.cpp part_axes.h
        part_palette.cpp part_palette.h
        power_throttling.h
        process_memory.h
        step_document.cpp step_document.h
        touch_gesture.cpp touch_gesture.h
        viewport_camera.cpp viewport_camera.h
        window_caption.h)
if(WIN32)
    target_sources(step_viewer PRIVATE power_throttling_windows.cpp process_memory_windows.cpp
        window_caption_windows.cpp)
    target_link_libraries(step_viewer PRIVATE dwmapi psapi)
else()
    target_sources(step_viewer PRIVATE process_memory_linux.cpp)
endif()
qt_add_shaders(step_viewer "model_shaders" PREFIX "/" FILES
    shaders/model.vert shaders/model.frag shaders/tint.frag shaders/cap.vert)

target_include_directories(step_viewer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(step_viewer PRIVATE step_core step_library Qt6::Quick Qt6::GuiPrivate)

# 版本号只写在根 CMakeLists.txt 的 project() 里，界面从 QCoreApplication::applicationVersion() 取
target_compile_definitions(step_viewer PRIVATE STEP_VIEWER_VERSION="${PROJECT_VERSION}")

# 安卓的版本号跟着 project() 走；versionCode 是整数，1.0.0 得 10000
math(EXPR android_version_code
    "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")

set_target_properties(step_viewer PROPERTIES
    WIN32_EXECUTABLE TRUE
    QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
    QT_ANDROID_VERSION_CODE ${android_version_code}
    QT_ANDROID_PACKAGE_NAME "local.stepviewer.app"
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")

# cmake --install 得到可直接运行的文件夹，位置由预设里的 CMAKE_INSTALL_PREFIX 指定；安卓的交付物是 apk 目标生成的安装包
if(WIN32)
    install(TARGETS step_viewer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    # 文件库只用 SQLite，其他数据库的驱动不带
    qt_generate_deploy_qml_app_script(TARGET step_viewer OUTPUT_SCRIPT deploy_script
        EXCLUDE_PLUGINS qsqlibase qsqlmimer qsqloci qsqlodbc qsqlpsql)
    install(SCRIPT ${deploy_script})

    # 发给别人的文件夹里要带的说明和第三方许可。许可的原文从本机的 OpenCASCADE 和编译器目录取，不在仓库里另存一份
    install(FILES "${CMAKE_SOURCE_DIR}/packaging/使用说明.txt" "${CMAKE_SOURCE_DIR}/packaging/第三方许可.txt"
        "${CMAKE_SOURCE_DIR}/packaging/启动 STEP 查看器.bat" DESTINATION .)
    set(occt_license_dir "${OpenCASCADE_INSTALL_PREFIX}/share/doc/opencascade")
    install(FILES "${occt_license_dir}/LICENSE_LGPL_21.txt" "${occt_license_dir}/OCCT_LGPL_EXCEPTION.txt"
        DESTINATION licenses/OpenCASCADE)
    get_filename_component(compiler_license_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(compiler_license_dir "${compiler_license_dir}/../licenses")
    # Qt 按 LGPL 第 3 版使用，它引用 GPL 第 3 版；这两份文本取编译器自带的
    install(FILES "${compiler_license_dir}/gcc/COPYING3.LIB" DESTINATION licenses/Qt RENAME LGPL-3.0.txt)
    install(FILES "${compiler_license_dir}/gcc/COPYING3" DESTINATION licenses/Qt RENAME GPL-3.0.txt)
    install(FILES "${compiler_license_dir}/gcc/COPYING3" DESTINATION licenses/MinGW RENAME GPL-3.0.txt)
    install(FILES "${compiler_license_dir}/gcc/COPYING.RUNTIME" DESTINATION licenses/MinGW
        RENAME GCC-RUNTIME-EXCEPTION.txt)
    install(FILES "${compiler_license_dir}/winpthreads/COPYING" DESTINATION licenses/MinGW
        RENAME winpthreads.txt)
    install(FILES "${compiler_license_dir}/mingw-w64/COPYING.MinGW-w64-runtime.txt" DESTINATION licenses/MinGW
        RENAME mingw-w64-runtime.txt)
endif()
