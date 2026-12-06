add_executable(photo-snap-phase0-tests
    phase0_baseline_test.cpp
)

target_link_libraries(photo-snap-phase0-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase0-baseline COMMAND photo-snap-phase0-tests)

add_executable(photo-snap-phase1-tests
    phase1_document_test.cpp
    ../src/core/ImageDocument.cpp
    ../src/core/ImageDocument.h
    ../src/core/PreviewRenderer.cpp
    ../src/core/PreviewRenderer.h
    ../src/core/ImageTransform.cpp
    ../src/core/ImageTransform.h
    ../src/core/ImageFilters.cpp
    ../src/core/ImageFilters.h
)

target_include_directories(photo-snap-phase1-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)

target_link_libraries(photo-snap-phase1-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase1-document COMMAND photo-snap-phase1-tests)

add_executable(photo-snap-phase2-tests
    phase2_transform_test.cpp
    ../src/core/ImageTransform.cpp
    ../src/core/ImageTransform.h
)

target_include_directories(photo-snap-phase2-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-phase2-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase2-transform COMMAND photo-snap-phase2-tests)

add_executable(photo-snap-phase3-tests
    phase3_adjustment_test.cpp
    ../src/core/ImageTransform.cpp
    ../src/core/ImageTransform.h
    ../src/core/ImageFilters.cpp
    ../src/core/ImageFilters.h
    ../src/core/PreviewRenderer.cpp
    ../src/core/PreviewRenderer.h
)

target_include_directories(photo-snap-phase3-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-phase3-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase3-adjustments COMMAND photo-snap-phase3-tests)

add_executable(photo-snap-phase4-tests
    phase4_filter_test.cpp
    ../src/core/ImageFilters.cpp
    ../src/core/ImageFilters.h
)

target_include_directories(photo-snap-phase4-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-phase4-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase4-filters COMMAND photo-snap-phase4-tests)

add_executable(photo-snap-phase5-tests
    phase5_undo_test.cpp
    ../src/core/ImageDocument.cpp
    ../src/core/ImageDocument.h
    ../src/commands/AdjustmentCommand.cpp
    ../src/commands/AdjustmentCommand.h
)

target_include_directories(photo-snap-phase5-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-phase5-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase5-undo COMMAND photo-snap-phase5-tests)

add_executable(photo-snap-phase6-tests
    phase6_export_test.cpp
    ../src/core/ImageExporter.cpp
    ../src/core/ImageExporter.h
    ../src/core/PreviewRenderer.cpp
    ../src/core/PreviewRenderer.h
    ../src/core/ImageTransform.cpp
    ../src/core/ImageTransform.h
    ../src/core/ImageFilters.cpp
    ../src/core/ImageFilters.h
)

target_include_directories(photo-snap-phase6-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-phase6-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase6-export COMMAND photo-snap-phase6-tests)

add_executable(photo-snap-phase7-tests
    phase7_benchmark_test.cpp
    ../src/core/ImageTransform.cpp
    ../src/core/ImageTransform.h
    ../src/core/ImageFilters.cpp
    ../src/core/ImageFilters.h
    ../src/core/PreviewRenderer.cpp
    ../src/core/PreviewRenderer.h
)

target_include_directories(photo-snap-phase7-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-phase7-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-phase7-benchmarks COMMAND photo-snap-phase7-tests)

add_executable(photo-snap-photo-view-tests
    photo_view_test.cpp
    ../src/photoview.cpp
    ../src/photoview.h
    ../resources/photosnap.qrc
)

target_include_directories(photo-snap-photo-view-tests
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(photo-snap-photo-view-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Quick
        Qt${QT_VERSION_MAJOR}::QuickWidgets
        Qt${QT_VERSION_MAJOR}::Qml
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME photo-snap-photo-view COMMAND photo-snap-photo-view-tests)
set_tests_properties(photo-snap-photo-view PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(photo-snap-scan-folder-cache-tests
    scan_folder_cache_test.cpp
    ../src/imagecache.cpp
    ../src/imagecache.h
    ../src/imagemetadata.cpp
    ../src/imagemetadata.h
)
target_include_directories(photo-snap-scan-folder-cache-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-scan-folder-cache-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Sql
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Test
)
if(QT_VERSION_MAJOR EQUAL 6 AND TARGET Qt6::QSQLiteDriverPlugin)
    qt_import_plugins(photo-snap-scan-folder-cache-tests INCLUDE Qt6::QSQLiteDriverPlugin)
endif()
add_test(NAME photo-snap-scan-folder-cache COMMAND photo-snap-scan-folder-cache-tests)

add_executable(photo-snap-photo-clustering-tests
    photo_clustering_test.cpp
    ../src/core/PhotoClustering.cpp
    ../src/core/PhotoClustering.h
)
target_include_directories(photo-snap-photo-clustering-tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(photo-snap-photo-clustering-tests
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Test
)
add_test(NAME photo-snap-photo-clustering COMMAND photo-snap-photo-clustering-tests)
