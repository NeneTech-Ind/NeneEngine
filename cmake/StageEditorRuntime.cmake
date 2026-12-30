# file(COPY) preserves timestamps and skips files with matching timestamps.
file(COPY ${dlls} DESTINATION "${destination}")

# A dependency can disappear from the triplet before the next link refreshes the log.
if(EXISTS "${import_log}")
    file(STRINGS "${import_log}" imports ENCODING UTF-8)
    foreach(path IN LISTS imports)
        get_filename_component(name "${path}" NAME)
        if(name MATCHES "\\.[dD][lL][lL]$" AND EXISTS "${bin}/${name}")
            file(COPY "${bin}/${name}" DESTINATION "${destination}")
        endif()
    endforeach()
endif()
