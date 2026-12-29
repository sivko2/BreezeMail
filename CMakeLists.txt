cmake_minimum_required(VERSION 3.21)

# Version of BreezeMail: v[MAJOR].[MINOR]-b[BUILDRUN]
set(BREEZE_VERSION_MAJOR 0)
set(BREEZE_VERSION_MINOR 10)

# "Application (client) ID" of BreezeMail at Microsoft, needed for Outlook.com accounts.
# README.md explains how to get one. It is public, not a secret. Empty: Outlook.com is turned off
set(BREEZE_MICROSOFT_CLIENT_ID "")

project(BreezeMail VERSION ${BREEZE_VERSION_MAJOR}.${BREEZE_VERSION_MINOR} LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Test build: unit tests plus an application that uses its own registry key, accepts an extra
# certificate authority and is driven by tests/TestDriver.cpp. Never ship it.
option(BREEZE_TEST "Build the tests and the test variant of the application" OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2 QuickDialogs2 Network Svg LinguistTools)

qt_standard_project_setup(REQUIRES 6.8)

# Content of downloaded design from Figma to Qt or similar
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/importedcontent/CMakeLists.txt")
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/importedcontent)
endif()

# ---------------------------------------------------------------------------
# BUILDRUN: increased by one on every build (buildrun.txt)
# ---------------------------------------------------------------------------
set(BREEZE_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
set(BREEZE_BUILDRUN_HEADER "${BREEZE_GENERATED_DIR}/breezemail_buildrun.h")
set(BREEZE_BUILDRUN_ISS "${BREEZE_GENERATED_DIR}/breezemail_version.iss")
set(_bump_arguments
    -DBUILDRUN_FILE=${CMAKE_SOURCE_DIR}/buildrun.txt
    -DHEADER_FILE=${BREEZE_BUILDRUN_HEADER}
    -DISS_FILE=${BREEZE_BUILDRUN_ISS}
    -DVERSION_MAJOR=${BREEZE_VERSION_MAJOR}
    -DVERSION_MINOR=${BREEZE_VERSION_MINOR})

# Make sure the header exists at configure time so the first compile works
execute_process(COMMAND ${CMAKE_COMMAND} ${_bump_arguments} -DBUMP=OFF
    -P ${CMAKE_SOURCE_DIR}/cmake/BumpBuildRun.cmake)

# Test builds do not count
if(NOT BREEZE_TEST)
    add_custom_target(bump_buildrun ALL
        COMMAND ${CMAKE_COMMAND} ${_bump_arguments} -DBUMP=ON
            -P ${CMAKE_SOURCE_DIR}/cmake/BumpBuildRun.cmake
        BYPRODUCTS ${BREEZE_BUILDRUN_HEADER} ${BREEZE_BUILDRUN_ISS}
        COMMENT "Increasing BreezeMail BUILDRUN"
        VERBATIM)
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
include(cmake/Llama.cmake)

# Mail code without user interface, shared with the unit tests
set(BREEZE_CORE_SOURCES
    src/SecureMemory.h src/SecureMemory.cpp
    src/HtmlSanitizer.h src/HtmlSanitizer.cpp
    src/ImapParser.h src/ImapParser.cpp
    src/Mime.h src/Mime.cpp
    src/ScanDocument.h src/ScanDocument.cpp
    src/LabelPrompt.h src/LabelPrompt.cpp
    src/DraftPrompt.h src/DraftPrompt.cpp
    src/MailLanguage.h src/MailLanguage.cpp
)

# Small model for labels, made by tools/labeltrain. It lies next to BreezeMail.exe
set(BREEZE_LABEL_MODEL ${CMAKE_SOURCE_DIR}/resources/models/labels.gguf)

qt_add_executable(BreezeMail
    src/main.cpp
    src/AppInfo.h src/AppInfo.cpp
    src/Settings.h src/Settings.cpp
    src/Translator.h src/Translator.cpp
    src/SingleInstance.h src/SingleInstance.cpp
    src/TrayController.h src/TrayController.cpp
    src/HelpDocument.h src/HelpDocument.cpp
    src/DohResolver.h src/DohResolver.cpp
    src/RequestFilter.h src/RequestFilter.cpp
    src/AccountStore.h src/AccountStore.cpp
    src/ContactStore.h src/ContactStore.cpp
    src/MicrosoftSignIn.h src/MicrosoftSignIn.cpp
    src/MailConnection.h src/MailConnection.cpp
    src/ImapClient.h src/ImapClient.cpp
    src/SmtpClient.h src/SmtpClient.cpp
    src/ImageStore.h src/ImageStore.cpp
    src/ImageLoader.h src/ImageLoader.cpp
    src/MessageListModel.h src/MessageListModel.cpp
    src/MessageView.h src/MessageView.cpp
    src/MailEngine.h src/MailEngine.cpp
    src/AttachmentOpener.h src/AttachmentOpener.cpp
    src/AiClient.h src/AiClient.cpp
    src/MailLabeler.h src/MailLabeler.cpp
    src/MailWriter.h src/MailWriter.cpp
    src/LocalModel.h src/LocalModel.cpp
    src/LabelModel.h src/LabelModel.cpp
    src/LocalLabeler.h src/LocalLabeler.cpp
    src/ModelStore.h src/ModelStore.cpp
    src/ScannerDevice.h src/ScannerDevice.cpp
    src/Scanner.h src/Scanner.cpp
    ${BREEZE_CORE_SOURCES}
    resources/breezemail.rc
)

if(NOT BREEZE_TEST)
    add_dependencies(BreezeMail bump_buildrun)
endif()

target_include_directories(BreezeMail PRIVATE ${BREEZE_GENERATED_DIR} src)

# The test variant talks to a local copy of the sign-in service
if(BREEZE_TEST)
    set(BREEZE_MICROSOFT_CLIENT_ID "test-client")
endif()

target_compile_definitions(BreezeMail PRIVATE
    BREEZE_MICROSOFT_CLIENT_ID="${BREEZE_MICROSOFT_CLIENT_ID}"
    BREEZE_VERSION_MAJOR=${BREEZE_VERSION_MAJOR}
    BREEZE_VERSION_MINOR=${BREEZE_VERSION_MINOR}
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

# ---------------------------------------------------------------------------
# Languages: the official ones of the European Union (src/Translator.cpp has the same list)
# ---------------------------------------------------------------------------
set(BREEZE_LANGUAGES bg cs da de el es et fi fr ga hr hu it lt lv mt nl pl pt ro sk sl sv)
set(BREEZE_HELP_FILES)
set(BREEZE_TS_FILES)
set(BREEZE_QT_TRANSLATIONS)
get_target_property(_breeze_qmake Qt6::qmake IMPORTED_LOCATION)
get_filename_component(_breeze_qt_bin "${_breeze_qmake}" DIRECTORY)

foreach(_language IN LISTS BREEZE_LANGUAGES)
    list(APPEND BREEZE_HELP_FILES resources/help/help_${_language}.html)
    list(APPEND BREEZE_TS_FILES i18n/breezemail_${_language}.ts)
    set(_qm "${_breeze_qt_bin}/../translations/qtbase_${_language}.qm")

    # Qt itself does not speak all of them
    if(EXISTS "${_qm}")
        set_source_files_properties("${_qm}" PROPERTIES QT_RESOURCE_ALIAS qtbase_${_language}.qm)
        list(APPEND BREEZE_QT_TRANSLATIONS "${_qm}")
    endif()
endforeach()

# After changing texts: cmake --build <dir> --target update_translations, then translate the new
# entries and run tools/i18ncheck.py. English has only the forms for one and many
qt_add_translations(TARGETS BreezeMail
    TS_FILES ${BREEZE_TS_FILES}
    PLURALS_TS_FILE i18n/breezemail_en.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -locations none -no-obsolete)
qt_add_resources(BreezeMail qt_translations PREFIX /i18n FILES ${BREEZE_QT_TRANSLATIONS})

qt_add_qml_module(BreezeMail
    URI BreezeMail
    QML_FILES
        qml/Main.qml
        qml/SplashWindow.qml
        qml/Sidebar.qml
        qml/MessageList.qml
        qml/MailToast.qml
        qml/MessagePane.qml
        qml/ComposePane.qml
        qml/WriteDialog.qml
        qml/ScanDialog.qml
        qml/AddressField.qml
        qml/AccountDialog.qml
        qml/PasswordDialog.qml
        qml/FolderDialog.qml
        qml/FolderMenu.qml
        qml/ContactsWindow.qml
        qml/CertificateDialog.qml
        qml/LinkDialog.qml
        qml/AttachmentDialog.qml
        qml/ConfirmDialog.qml
        qml/SettingsDialog.qml
        qml/HelpDialog.qml
        qml/AboutDialog.qml
        qml/ExitDialog.qml
        qml/PushButton.qml
        qml/IconButton.qml
    RESOURCES
        resources/icons/breezemail.svg
        resources/images/splash.svg
        resources/images/pronic_apps_logo.png
        resources/help/help.html
        ${BREEZE_HELP_FILES}
        resources/filters/blocklist.txt
)

set_target_properties(BreezeMail PROPERTIES WIN32_EXECUTABLE TRUE)

target_link_libraries(BreezeMail PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::Svg
    advapi32 crypt32 elscore user32 shell32 shlwapi ole32 oleaut32 uuid wiaguid
    llama ggml ggml-base delayimp)

# The DLLs of llama.cpp are loaded when a local model is used for the first time, so BreezeMail
# also starts on processors that cannot run them
target_link_options(BreezeMail PRIVATE /DELAYLOAD:llama.dll /DELAYLOAD:ggml.dll /DELAYLOAD:ggml-base.dll)
add_dependencies(BreezeMail ggml-cpu ggml-vulkan)
add_custom_command(TARGET BreezeMail POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${BREEZE_LLAMA_DLLS} ${BREEZE_LABEL_MODEL} $<TARGET_FILE_DIR:BreezeMail>
    VERBATIM)

install(TARGETS BreezeMail RUNTIME DESTINATION .)

# ---------------------------------------------------------------------------
# Tests: cmake -DBREEZE_TEST=ON, then ctest
# ---------------------------------------------------------------------------
if(BREEZE_TEST)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()

    target_sources(BreezeMail PRIVATE tests/TestDriver.h tests/TestDriver.cpp)
    target_include_directories(BreezeMail PRIVATE tests)
    target_compile_definitions(BreezeMail PRIVATE BREEZE_TEST)
    target_link_libraries(BreezeMail PRIVATE Qt6::Test)

    qt_add_executable(tst_mail tests/tst_mail.cpp ${BREEZE_CORE_SOURCES})
    target_include_directories(tst_mail PRIVATE src)
    target_compile_definitions(tst_mail PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(tst_mail PRIVATE Qt6::Core Qt6::Gui Qt6::Test elscore)
    add_test(NAME tst_mail COMMAND tst_mail)
endif()

# ---------------------------------------------------------------------------
# Installer (Inno Setup): cmake --build <dir> --target installer
# ---------------------------------------------------------------------------
get_filename_component(_breeze_compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
find_program(BREEZE_WINDEPLOYQT windeployqt HINTS "${_breeze_qt_bin}")
find_program(BREEZE_ISCC ISCC
    HINTS "$ENV{LOCALAPPDATA}/Programs/Inno Setup 6"
          "C:/Program Files (x86)/Inno Setup 6"
          "C:/Program Files/Inno Setup 6")

set(BREEZE_DEPLOY_DIR "${CMAKE_BINARY_DIR}/deploy")

# The compiler's runtime goes next to BreezeMail.exe. For MSVC windeployqt would only add the
# redistributable's installer, so its DLLs are copied from Visual Studio instead
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    set(_breeze_runtime --no-compiler-runtime)
    set(_breeze_copy_runtime COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} ${BREEZE_DEPLOY_DIR})
else()
    set(_breeze_runtime --compiler-runtime)
endif()

if(BREEZE_WINDEPLOYQT AND BREEZE_ISCC AND NOT BREEZE_TEST)
    add_custom_target(installer
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${BREEZE_DEPLOY_DIR}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${BREEZE_DEPLOY_DIR}
        COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:BreezeMail> ${BREEZE_LLAMA_DLLS} ${BREEZE_LABEL_MODEL} ${BREEZE_DEPLOY_DIR}
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/resources/models/LICENSE.txt ${BREEZE_DEPLOY_DIR}/labels-LICENSE.txt
        COMMAND ${CMAKE_COMMAND} -E copy ${llama_SOURCE_DIR}/LICENSE ${BREEZE_DEPLOY_DIR}/llama.cpp-LICENSE.txt
        # The shader compiler inside ggml-vulkan.dll
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/vk-shaderc/_deps/shaderc-src/LICENSE ${BREEZE_DEPLOY_DIR}/shaderc-LICENSE.txt
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/vk-shaderc/_deps/glslang-src/LICENSE.txt ${BREEZE_DEPLOY_DIR}/glslang-LICENSE.txt
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/vk-shaderc/_deps/spirv-tools-src/LICENSE ${BREEZE_DEPLOY_DIR}/SPIRV-Tools-LICENSE.txt
        COMMAND ${CMAKE_COMMAND} -E env "PATH=${_breeze_compiler_bin};${_breeze_qt_bin};$ENV{PATH}"
            ${BREEZE_WINDEPLOYQT} --release ${_breeze_runtime} --no-translations --no-opengl-sw
            --skip-plugin-types qmltooling,generic --exclude-plugins qpdf
            --qmldir ${CMAKE_SOURCE_DIR}/qml ${BREEZE_DEPLOY_DIR}/BreezeMail.exe
        ${_breeze_copy_runtime}
        COMMAND ${BREEZE_ISCC} /Q
            "/DSourceDir=${BREEZE_DEPLOY_DIR}"
            "/DVersionFile=${BREEZE_BUILDRUN_ISS}"
            "/O${CMAKE_SOURCE_DIR}/installables"
            ${CMAKE_SOURCE_DIR}/installer/BreezeMail.iss
        DEPENDS BreezeMail
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/installer
        COMMENT "Building BreezeMail installer"
        VERBATIM)
else()
    message(STATUS "BreezeMail: 'installer' target disabled (windeployqt or Inno Setup not found, or test build)")
endif()
