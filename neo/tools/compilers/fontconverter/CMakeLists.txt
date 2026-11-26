project(idFont)

set(src_tools_core
	${CMAKE_SOURCE_DIR}/sys/stub/sys_stub.cpp
	${CMAKE_SOURCE_DIR}/framework/CmdSystem.cpp
	${CMAKE_SOURCE_DIR}/framework/CVarSystem.cpp
	${CMAKE_SOURCE_DIR}/framework/FileSystem.cpp
	${CMAKE_SOURCE_DIR}/framework/File.cpp
	${CMAKE_SOURCE_DIR}/framework/File_Manifest.cpp
	${CMAKE_SOURCE_DIR}/framework/File_Resource.cpp
	${CMAKE_SOURCE_DIR}/framework/File_SaveGame.cpp
	${CMAKE_SOURCE_DIR}/framework/File_Zip.cpp
	${CMAKE_SOURCE_DIR}/framework/Compressor.cpp
	${CMAKE_SOURCE_DIR}/framework/Zip.cpp)
source_group("Framework" FILES ${src_tools_core})

set(src_fontconvert	fontconvert.cpp)
source_group("FontConverter" FILES ${src_fontconvert})

add_executable(${PROJECT_NAME} ${src_tools_core} ${src_fontconvert})
add_dependencies(${PROJECT_NAME} idLib external)
target_compile_definitions(${PROJECT_NAME} PRIVATE ID_EXTERNAL_TOOLS)
target_link_libraries(${PROJECT_NAME} idLib external ${sys_libs} ${sys_thirdparty})
if(USE_PRECOMPILED_HEADERS)
	target_precompile_headers(${PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/idlib/precompiled.h)
endif()
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
	set_target_properties(${PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<1:>${CMAKE_SOURCE_DIR}/../bin/x86_64)
else()
	set_target_properties(${PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<1:>${CMAKE_SOURCE_DIR}/../bin/x86)
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES FOLDER "exes")