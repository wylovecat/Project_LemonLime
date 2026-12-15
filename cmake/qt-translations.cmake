# ==================================================================================
# Qt's own translations
#
# Qt draws some of the text itself: the standard buttons of a dialog (OK/Cancel),
# message boxes and the file dialogs.  Their strings live in qtbase_<locale>.qm,
# a catalogue separate from LemonLime's own.  This module finds it once and hands
# the result to the three places that need it:
#
#   LEMON_QT_TRANSLATIONS_DIR  where the catalogues live in the Qt installation
#   LEMON_QT_CATALOGUES        the files for the languages LemonLime offers
#   LEMON_QT_TRANSLATION_QRC   a resource file that embeds them into the executable
#
# Embedding is what makes the static single-file Linux build work: its Qt was
# linked in on a build machine, so QLibraryInfo::TranslationsPath points at a
# directory that does not exist on the machine that runs the binary.
# ==================================================================================

set(LEMON_QT_TRANSLATIONS_DIR "")
set(LEMON_QT_CATALOGUES "")

if(TARGET ${LEMON_QT_LIBNAME}::qmake)
    get_target_property(_lemon_qt_qmake ${LEMON_QT_LIBNAME}::qmake IMPORTED_LOCATION)

    if(_lemon_qt_qmake)
        get_filename_component(_lemon_qt_bin "${_lemon_qt_qmake}" DIRECTORY)
        get_filename_component(_lemon_qt_root "${_lemon_qt_bin}" DIRECTORY)

        if(IS_DIRECTORY "${_lemon_qt_root}/translations")
            set(LEMON_QT_TRANSLATIONS_DIR "${_lemon_qt_root}/translations")
        endif()
    endif()
endif()

# Only the catalogues of the languages LemonLime itself ships are useful; Qt has
# about ninety of them.
if(LEMON_QT_TRANSLATIONS_DIR)
    foreach(_lemon_ts ${TRANSLATIONS_TS})
        get_filename_component(_lemon_locale "${_lemon_ts}" NAME_WE)

        foreach(_lemon_prefix qtbase_ qt_)
            if(EXISTS "${LEMON_QT_TRANSLATIONS_DIR}/${_lemon_prefix}${_lemon_locale}.qm")
                list(APPEND LEMON_QT_CATALOGUES "${_lemon_prefix}${_lemon_locale}.qm")
                break()
            endif()
        endforeach()
    endforeach()
endif()

option(EMBED_QT_TRANSLATIONS
       "Embed Qt's own catalogues in the executable (required by the static build)" ON)
LEMONLOG(EMBED_QT_TRANSLATIONS)

set(LEMON_QT_TRANSLATION_QRC "")

if(EMBED_QT_TRANSLATIONS AND LEMON_QT_CATALOGUES)
    # rcc is happiest with a resource tree inside the build directory; the files are
    # small (one per language), so copying them costs nothing.
    set(_lemon_qt_qm_dir "${CMAKE_BINARY_DIR}/qt-translations")
    file(MAKE_DIRECTORY "${_lemon_qt_qm_dir}")
    set(_lemon_qt_qrc "<RCC>\n    <qresource prefix=\"/lang\">\n")

    foreach(_lemon_catalogue ${LEMON_QT_CATALOGUES})
        configure_file("${LEMON_QT_TRANSLATIONS_DIR}/${_lemon_catalogue}"
                       "${_lemon_qt_qm_dir}/${_lemon_catalogue}" COPYONLY)
        string(APPEND _lemon_qt_qrc
               "        <file alias=\"${_lemon_catalogue}\">${_lemon_qt_qm_dir}/${_lemon_catalogue}</file>\n")
    endforeach()

    string(APPEND _lemon_qt_qrc "    </qresource>\n</RCC>\n")

    set(LEMON_QT_TRANSLATION_QRC "${CMAKE_BINARY_DIR}/qt-translations.qrc")
    file(WRITE "${LEMON_QT_TRANSLATION_QRC}" "${_lemon_qt_qrc}")
    message(STATUS "Qt translations: embedding ${LEMON_QT_CATALOGUES}")
elseif(EMBED_QT_TRANSLATIONS)
    message(STATUS "Qt translations: none found next to this Qt, Qt's own widgets stay in English")
endif()
