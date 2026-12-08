# Copies the normalised SDL_config.h over SDL's generated copy so the C99 header
# probes are present regardless of how SDL was configured.
if(EXISTS "${SRC}")
  file(COPY_FILE "${SRC}" "${DST_DIR}/SDL_config.h" ONLY_IF_DIFFERENT)
endif()
