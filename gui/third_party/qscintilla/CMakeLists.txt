# QScintilla 2.14.1 (GPL-3.0), vendored unmodified for the Editor workspace
# (D-238, IDE-1). Built as a static library with the pinned Qt kit; the
# source lists follow src/qscintilla.pro. Do not patch these sources: put a
# needed fix in a subclass under gui/ide/.
file(GLOB QSCI_SOURCES CONFIGURE_DEPENDS
     src/*.cpp scintilla/src/*.cpp scintilla/lexlib/*.cpp scintilla/lexers/*.cpp)
list(FILTER QSCI_SOURCES EXCLUDE REGEX "MacPasteboardMime\.cpp$")
file(GLOB QSCI_HEADERS CONFIGURE_DEPENDS src/Qsci/*.h src/*.h)
add_library(evolver-qscintilla STATIC ${QSCI_SOURCES} ${QSCI_HEADERS})
set_target_properties(evolver-qscintilla PROPERTIES AUTOMOC ON)
target_compile_definitions(evolver-qscintilla PRIVATE SCINTILLA_QT SCI_LEXER INCLUDE_DEPRECATED_FEATURES)
target_include_directories(evolver-qscintilla
    PUBLIC src
    PRIVATE scintilla/include scintilla/lexlib scintilla/src)
target_link_libraries(evolver-qscintilla PUBLIC Qt6::Widgets Qt6::PrintSupport)
target_compile_options(evolver-qscintilla PRIVATE -w)
