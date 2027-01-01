# The list in src/SOURCES, and what each layer may include.

# Sources of the builds named (classic, sdl, both, ...), in the list's order,
# into OUT; only those of one layer when a fifth word names it.
function(bt_sources OUT)
    cmake_parse_arguments(BT "" "LAYER" "BUILDS" ${ARGN})
    file(STRINGS ${PROJECT_SOURCE_DIR}/src/SOURCES lines REGEX "^[a-z]")
    set(found)
    foreach(line ${lines})
        string(REGEX REPLACE " +" ";" words "${line}")
        list(GET words 0 layer)
        list(GET words 1 build)
        list(GET words 2 file)
        if(build IN_LIST BT_BUILDS AND (NOT BT_LAYER OR layer STREQUAL BT_LAYER))
            list(APPEND found src/${file})
        endif()
    endforeach()
    set(${OUT} ${found} PARENT_SCOPE)
endfunction()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/SOURCES)

# A file that is in no layer is an error, so a new one has to be given a place.
file(GLOB BT_ON_DISK RELATIVE ${PROJECT_SOURCE_DIR} CONFIGURE_DEPENDS src/*.c)
bt_sources(BT_LISTED BUILDS both classic sdl timing match shots)
list(REMOVE_ITEM BT_ON_DISK ${BT_LISTED})
if(BT_ON_DISK)
    message(FATAL_ERROR "${BT_ON_DISK}: give it a layer in src/SOURCES")
endif()

# ---- What a layer must not reach, directly or through a header ----
set(BT_TOOLBOX Quickdraw.h QDOffscreen.h Windows.h Events.h Fonts.h Menus.h
    TextEdit.h Dialogs.h Memory.h Resources.h ToolUtils.h OSUtils.h Sound.h
    Gestalt.h Files.h game.h)
set(BT_SDL SDL2/SDL.h SDL.h sdl_backend.h)
set(BT_NOT_FOR_rules ${BT_TOOLBOX} ${BT_SDL} peertalk.h clog.h net.h app.h
    renderer.h input.h sound.h screens.h artdefs.h anim.h
    stdio.h stdlib.h time.h)
set(BT_NOT_FOR_network ${BT_SDL} renderer.h input.h sound.h screens.h)
set(BT_NOT_FOR_screens ${BT_TOOLBOX} ${BT_SDL} peertalk.h)
set(BT_NOT_FOR_backends peertalk.h net.h)
set(BT_NOT_FOR_main peertalk.h)

# GameKit: the backends and main may use all of it, the others only its
# text, the rules not even that.
file(GLOB BT_GAMEKIT RELATIVE ${gamekit_SOURCE_DIR}/src
     ${gamekit_SOURCE_DIR}/src/*/*.h ${gamekit_SOURCE_DIR}/src/*/*/*.h)
list(TRANSFORM BT_GAMEKIT REPLACE ".*/" "")
foreach(layer rules network screens)
    list(APPEND BT_NOT_FOR_${layer} ${BT_GAMEKIT})
endforeach()
list(REMOVE_ITEM BT_NOT_FOR_network gk_text.h)
list(REMOVE_ITEM BT_NOT_FOR_screens gk_text.h)

# One folder of headers a layer, first in its include path, in place of
# include/: links to what it may use, and an #error for each of the rest, so
# that a breach does not compile and the compiler says by which way it came.
file(GLOB BT_HEADERS RELATIVE ${PROJECT_SOURCE_DIR}/include
     CONFIGURE_DEPENDS include/*.h include/*.def)
foreach(layer rules network screens backends main)
    set(folder ${CMAKE_BINARY_DIR}/layers/${layer})
    file(REMOVE_RECURSE ${folder})
    file(MAKE_DIRECTORY ${folder}/SDL2)
    foreach(header ${BT_HEADERS})
        if(NOT header IN_LIST BT_NOT_FOR_${layer})
            file(CREATE_LINK ${PROJECT_SOURCE_DIR}/include/${header}
                 ${folder}/${header} SYMBOLIC)
        endif()
    endforeach()
    foreach(header ${BT_NOT_FOR_${layer}})
        file(WRITE ${folder}/${header}
             "#error \"the ${layer} must not use ${header}: notes/architecture.md\"\n")
    endforeach()
    set(BT_LAYER_${layer} ${folder})
endforeach()
