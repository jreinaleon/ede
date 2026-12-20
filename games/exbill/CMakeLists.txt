# SPDX-License-Identifier: GPL-2.0-or-later
# eXBill (exbill): keep the Bills off the network

ede_game_executable(
    NAME exbill
    SOURCES
        Bucket.cpp
        Cable.cpp
        Computer.cpp
        Game.cpp
        Horde.cpp
        Library.cpp
        Monster.cpp
        Network.cpp
        Picture.cpp
        Scorelist.cpp
        Spark.cpp
        dialogs.cpp
        field.cpp
)

target_compile_definitions(exbill PRIVATE
    EXBILL_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}/ede-games/exbill"
    EXBILL_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")

install(DIRECTORY pixmaps
    DESTINATION share/ede-games/exbill
    PATTERN "Makefile*" EXCLUDE)

ede_game_translations(DOMAIN exbill DIR locale)

install(FILES exbill.desktop DESTINATION share/applications)
