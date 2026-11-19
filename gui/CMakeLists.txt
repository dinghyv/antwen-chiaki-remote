
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(APPLE)
	enable_language(OBJCXX)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Concurrent Svg Qml Quick Widgets)
if(Qt6_VERSION VERSION_GREATER_EQUAL "6.10.0")
	find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()

find_package(Qt6 COMPONENTS WebEngineQuick)
find_package(Qt6 COMPONENTS DBus)

if(WIN32)
	add_definitions(-DWIN32_LEAN_AND_MEAN)
endif()

set(CORE_SOURCE_FILES
	include/exception.h
	include/discoverymanager.h
	src/discoverymanager.cpp
	include/streamsession.h
	src/streamsession.cpp
	include/sessionlog.h
	src/sessionlog.cpp
	include/settings.h
	src/settings.cpp
	include/host.h
	src/host.cpp
	include/controllermanager.h
	src/controllermanager.cpp
	include/psnaccountid.h
	src/psnaccountid.cpp
	include/psntoken.h
	src/psntoken.cpp
	include/psnapiclient.h
	src/psnapiclient.cpp
	include/jsonrequester.h
	src/jsonrequester.cpp
	include/qmlmainwindow.h
	src/qmlmainwindow.cpp
	include/qmlbackend.h
	src/qmlbackend.cpp
	include/qmlcontroller.h
	src/qmlcontroller.cpp
	include/qmlsettings.h
	src/qmlsettings.cpp
	include/c2_interpolator.h
	src/c2_interpolator.cpp
	include/qmlsvgprovider.h
	src/qmlsvgprovider.cpp
	include/systemdinhibit.h
	src/systemdinhibit.cpp
	)
set(QRC_FILES
	res/resources.qrc
	src/qml/qml.qrc
)
set(RESOURCE_FILES "")

if(APPLE)
	list(APPEND RESOURCE_FILES "chiaking.icns")
elseif(WIN32)
	set(WINDOWS_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/chiaking.ico")
	set(WINDOWS_APP_RESOURCE "${CMAKE_CURRENT_BINARY_DIR}/chiaking.rc")
	configure_file(
		${CMAKE_CURRENT_SOURCE_DIR}/chiaking.rc.in
		"${WINDOWS_APP_RESOURCE}"
		@ONLY)
	set_property(SOURCE "${WINDOWS_APP_RESOURCE}" APPEND PROPERTY OBJECT_DEPENDS "${WINDOWS_APP_ICON}")
	list(APPEND RESOURCE_FILES "${WINDOWS_APP_RESOURCE}")
endif()

if(CHIAKI_ENABLE_STEAMDECK_NATIVE AND LINUX)
	list(APPEND CORE_SOURCE_FILES
		include/sdinputcontext.h
		src/sdinputcontext.cpp
	)
endif()

if(APPLE)
	list(APPEND CORE_SOURCE_FILES
		include/macMicPermission.h
		src/macMicPermission.m
		include/macWakeSleep.h
		src/macWakeSleep.cpp
	)
elseif(WIN32)
	list(APPEND CORE_SOURCE_FILES
		include/windowsWakeSleep.h
		src/windowsWakeSleep.cpp
		include/webview2_login.h
		src/webview2_login.cpp
	)
endif()

add_library(placebo-libav-impl src/libav_impl.c)
target_link_libraries(placebo-libav-impl PkgConfig::LIBPLACEBO FFMPEG::avcodec FFMPEG::avutil FFMPEG::avformat)

add_library(chiaki_gui_deps INTERFACE)
target_include_directories(chiaki_gui_deps INTERFACE include)
if(WIN32)
	target_include_directories(chiaki_gui_deps INTERFACE "${CMAKE_SOURCE_DIR}/third-party/webview2")
	target_link_libraries(chiaki_gui_deps INTERFACE ole32)
	if(MINGW)
		set_source_files_properties(src/webview2_login.cpp PROPERTIES COMPILE_OPTIONS "-fms-extensions")
	endif()
endif()

target_link_libraries(chiaki_gui_deps INTERFACE PkgConfig::LIBPLACEBO placebo-libav-impl chiaki-lib)
if(CHIAKI_ENABLE_CLI)
	target_compile_definitions(chiaki_gui_deps INTERFACE CHIAKI_ENABLE_CLI)
	target_link_libraries(chiaki_gui_deps INTERFACE chiaki-cli-lib)
endif()

target_link_libraries(chiaki_gui_deps INTERFACE Qt::Core Qt::Gui Qt::GuiPrivate Qt::Concurrent Qt::Svg Qt::Qml Qt::Quick Qt::Widgets)
if (${Qt6DBus_FOUND} AND NOT WIN32)
	target_link_libraries(chiaki_gui_deps INTERFACE Qt::DBus)
if (NOT APPLE)
	target_compile_definitions(chiaki_gui_deps INTERFACE CHIAKI_HAVE_DBUS)
endif()
endif()
if (${Qt6WebEngineQuick_FOUND})
	target_link_libraries(chiaki_gui_deps INTERFACE Qt::WebEngineQuick)
	target_compile_definitions(chiaki_gui_deps INTERFACE CHIAKI_HAVE_WEBENGINE)
endif()
target_link_libraries(chiaki_gui_deps INTERFACE SDL2::SDL2)
if(CHIAKI_ENABLE_SPEEX)
	target_link_libraries(chiaki_gui_deps INTERFACE PkgConfig::SpeexDSP)
	target_compile_definitions(chiaki_gui_deps INTERFACE CHIAKI_GUI_ENABLE_SPEEX)
endif()
if(CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER)
	target_compile_definitions(chiaki_gui_deps INTERFACE CHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER)
endif()
if(CHIAKI_ENABLE_SETSU)
	target_link_libraries(chiaki_gui_deps INTERFACE setsu)
	target_compile_definitions(chiaki_gui_deps INTERFACE CHIAKI_GUI_ENABLE_SETSU)
endif()
if(CHIAKI_ENABLE_STEAMDECK_NATIVE)
	target_link_libraries(chiaki_gui_deps INTERFACE sdeck)
	target_compile_definitions(chiaki_gui_deps INTERFACE QT_STATICPLUGIN CHIAKI_GUI_ENABLE_STEAMDECK_NATIVE)
endif()
if(CHIAKI_ENABLE_STEAM_SHORTCUT)
	target_link_libraries(chiaki_gui_deps INTERFACE cpp-steam-tools)
	target_compile_definitions(chiaki_gui_deps INTERFACE CHIAKI_GUI_ENABLE_STEAM_SHORTCUT)
endif()
if(NOT CHIAKI_ENABLE_FFMPEG_DECODER)
	message(FATAL_ERROR "Chiaki GUI requires CHIAKI_ENABLE_FFMPEG_DECODER=ON")
endif()
if(APPLE)
	target_link_libraries(chiaki_gui_deps INTERFACE "-framework AVFoundation" "-framework IOKit")
endif()

add_library(chiaki_gui_core OBJECT ${CORE_SOURCE_FILES})
target_link_libraries(chiaki_gui_core PRIVATE chiaki_gui_deps)

add_executable(chiaki WIN32
	src/main.cpp
	$<TARGET_OBJECTS:chiaki_gui_core>
	${QRC_FILES}
	${RESOURCE_FILES}
)
target_link_libraries(chiaki PRIVATE chiaki_gui_deps)

set_target_properties(chiaki PROPERTIES
		MACOSX_BUNDLE TRUE
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/MacOSXBundleInfo.plist.in"
		MACOSX_BUNDLE_BUNDLE_NAME chiaki-ng
		MACOSX_BUNDLE_BUNDLE_VERSION ${CHIAKI_VERSION}
		MACOSX_BUNDLE_COPYRIGHT "thestr4ng3r (AGPLv3)"
		MACOSX_BUNDLE_GUI_IDENTIFIER "org.streetpea.chiaking"
		MACOSX_BUNDLE_ICON_FILE chiaking.icns
		RESOURCE "${RESOURCE_FILES}")
if(WIN32)
	set_target_properties(chiaki PROPERTIES OUTPUT_NAME "antwen-remote")
endif()

install(TARGETS chiaki
		RUNTIME DESTINATION bin
		BUNDLE DESTINATION bin)
install(FILES chiaking.desktop DESTINATION share/applications)
install(FILES chiaking.png DESTINATION share/icons/hicolor/512x512/apps)
install(FILES io.github.streetpea.Chiaki4deck.appdata.xml DESTINATION share/metainfo)

if(CHIAKI_ENABLE_TESTS)
	add_executable(test_c2_interpolator
		tests/test_c2_interpolator.cpp
		include/c2_interpolator.h
		src/c2_interpolator.cpp
	)
	target_include_directories(test_c2_interpolator PRIVATE include)
	target_link_libraries(test_c2_interpolator PRIVATE PkgConfig::LIBPLACEBO chiaki-lib)
	add_test(NAME test_c2_interpolator COMMAND test_c2_interpolator)
else()
	add_executable(test_c2_interpolator EXCLUDE_FROM_ALL
		tests/test_c2_interpolator.cpp
		include/c2_interpolator.h
		src/c2_interpolator.cpp
	)
	target_include_directories(test_c2_interpolator PRIVATE include)
	target_link_libraries(test_c2_interpolator PRIVATE PkgConfig::LIBPLACEBO chiaki-lib)
endif()
