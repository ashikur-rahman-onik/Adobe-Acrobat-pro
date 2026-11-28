cmake_minimum_required(VERSION 3.16)
project(AcrobatXPDFStudio VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Windows 7 API baseline
add_compile_definitions(APP_VERSION_STR="${PROJECT_VERSION}" _WIN32_WINNT=0x0601 WINVER=0x0601 UNICODE _UNICODE NOMINMAX)
if(MSVC)
  add_compile_options(/utf-8 /Zc:__cplusplus /W3)
endif()

find_package(Qt5 5.15 REQUIRED COMPONENTS Widgets PrintSupport Network)

set(MUPDF_ROOT   "" CACHE PATH "MuPDF source root (contains include/mupdf)")
set(MUPDF_LIBDIR "" CACHE PATH "Directory with libmupdf.lib and libthirdparty.lib")
if(NOT MUPDF_ROOT OR NOT MUPDF_LIBDIR)
  message(FATAL_ERROR "Set -DMUPDF_ROOT and -DMUPDF_LIBDIR")
endif()

add_library(pdfcore STATIC src/pdf_document.cpp src/pdf_document.h)
target_include_directories(pdfcore PUBLIC src ${MUPDF_ROOT}/include)
target_link_libraries(pdfcore PUBLIC Qt5::Gui
  ${MUPDF_LIBDIR}/libmupdf.lib ${MUPDF_LIBDIR}/libthirdparty.lib
  advapi32 gdi32 user32 comdlg32 shell32)

add_executable(AcrobatXPDFStudio WIN32
  src/main.cpp src/main_window.cpp src/main_window.h
  src/page_view.cpp src/page_view.h
  src/document_tab.cpp src/document_tab.h
  src/thumbnail_list.cpp src/thumbnail_list.h
  resources/app.rc)
target_link_libraries(AcrobatXPDFStudio PRIVATE pdfcore Qt5::Widgets Qt5::PrintSupport Qt5::Network)

enable_testing()
add_executable(smoke_test tests/smoke_test.cpp)
target_link_libraries(smoke_test PRIVATE pdfcore)
add_test(NAME smoke COMMAND smoke_test)
