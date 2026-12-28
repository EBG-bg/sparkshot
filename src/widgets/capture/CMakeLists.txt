# Required to generate MOC
target_sources(
        flameshot
        PRIVATE buttonhandler.h
        canvasbackup.h
        capturebutton.h
        capturetoolbutton.h
        capturewidget.h
        hovereventfilter.h
        overlaymessage.h
        selectionwidget.h
        sizeindicator.h
        magnifierwidget.h
        notifierbox.h
        modificationcommand.h)

target_sources(
        flameshot
        PRIVATE buttonhandler.cpp
        canvasbackup.cpp
        capturebutton.cpp
        capturetoolbutton.cpp
        capturewidget.cpp
        hovereventfilter.cpp
        overlaymessage.cpp
        notifierbox.cpp
        selectionwidget.cpp
        sizeindicator.cpp
        magnifierwidget.cpp
        modificationcommand.cpp)

if (WIN32)
    target_sources(flameshot PRIVATE capturescreens.cpp capturescreens.h
            scrollcaptureeditor.cpp scrollcapturesession.cpp scrollcapturesession.h
            windowregions.cpp windowregions.h)
    target_link_libraries(flameshot dwmapi)
endif()
