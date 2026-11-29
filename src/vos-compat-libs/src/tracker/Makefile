# Tracker 2.3.6, including C generated with Vala from the Debian source.
CC ?= cc
AR ?= ar
BUILD_DIR ?= $(abspath ../../../../build/tracker2)
CFLAGS ?= -O2 -fPIC -fstack-protector-strong -Wno-incompatible-pointer-types -Wno-deprecated-declarations -Wno-discarded-qualifiers
PACKAGES = gio-unix-2.0 gmodule-2.0 json-glib-1.0 libsoup-2.4 libxml-2.0 sqlite3 uuid
CPPFLAGS += -DTRACKER_COMPILATION -DG_LOG_DOMAIN='"Tracker"' -D_FILE_OFFSET_BITS=64 \
            -D_GNU_SOURCE -D_LARGEFILE64_SOURCE -D_FORTIFY_SOURCE=2 \
            -I. -Isrc -Iicu67 \
            $(shell pkg-config --cflags $(PACKAGES))
LIBS = $(shell pkg-config --libs $(PACKAGES)) -lm -lstemmer
ICU = $(addprefix $(COMPAT_LIBDIR)/,libicuuc.so.67.1 libicui18n.so.67.1 libicudata.so.67.1)

include sources.mk

DATA_OBJECTS = $(addprefix $(BUILD_DIR)/,$(DATA_C:.c=.o))
BACKEND_OBJECTS = $(addprefix $(BUILD_DIR)/,$(BACKEND_C:.c=.o))
GROUPS = GVDB COMMON QUERY FTS SPARQL_C SPARQL_VALA REMOTE BUS DIRECT
LIBS_BUILD = $(addprefix $(BUILD_DIR)/,$(addsuffix .a,$(GROUPS)))
OBJECTS = $(DATA_OBJECTS) $(BACKEND_OBJECTS) \
          $(foreach group,$(GROUPS),$(addprefix $(BUILD_DIR)/,$($(group)_C:.c=.o)))
EXPORTS = src/libtracker-sparql-backend/tracker-sparql-2.map
DATA_LIB = $(BUILD_DIR)/libtracker-data.so
SPARQL_LIB = $(BUILD_DIR)/libtracker-sparql-2.0.so.0.306.0
COMMON_ARCHIVES = $(BUILD_DIR)/COMMON.a $(BUILD_DIR)/GVDB.a $(BUILD_DIR)/QUERY.a

.PHONY: all
all: $(DATA_LIB) $(SPARQL_LIB)

$(DATA_LIB): $(DATA_OBJECTS) $(BUILD_DIR)/FTS.a $(COMMON_ARCHIVES) $(ICU)
	$(CC) -shared $(LDFLAGS) -Wl,--as-needed,-soname,libtracker-data.so \
	    -Wl,-rpath-link,"$(COMPAT_LIBDIR)" -o "$@" $(DATA_OBJECTS) \
	    -Wl,--whole-archive $(BUILD_DIR)/FTS.a -Wl,--no-whole-archive \
	    -Wl,--start-group $(COMMON_ARCHIVES) -Wl,--end-group $(LIBS) $(ICU)

$(SPARQL_LIB): $(BACKEND_OBJECTS) $(LIBS_BUILD) $(DATA_LIB) $(EXPORTS)
	$(CC) -shared $(LDFLAGS) -Wl,--as-needed,-z,defs,-soname,libtracker-sparql-2.0.so.0 \
	    -Wl,-rpath,/usr/lib/x86_64-linux-gnu/tracker-2.0 -Wl,-rpath-link,"$(COMPAT_LIBDIR)" \
	    -Wl,--version-script,"$(EXPORTS)" -o "$@" $(BACKEND_OBJECTS) \
	    -Wl,--whole-archive $(BUILD_DIR)/SPARQL_C.a $(BUILD_DIR)/SPARQL_VALA.a -Wl,--no-whole-archive \
	    -Wl,--start-group $(BUILD_DIR)/REMOTE.a $(BUILD_DIR)/BUS.a $(BUILD_DIR)/DIRECT.a \
	    $(DATA_LIB) $(COMMON_ARCHIVES) $(BUILD_DIR)/FTS.a -Wl,--end-group $(LIBS) $(ICU)

define archive
$(BUILD_DIR)/$(1).a: $(addprefix $(BUILD_DIR)/,$($(1)_C:.c=.o))
	$$(AR) rcs "$$@" $$^
endef
$(foreach group,$(GROUPS),$(eval $(call archive,$(group))))

COMMON_HEADERS = src/libtracker-common
SPARQL_HEADERS = src/libtracker-sparql
DATA_HEADERS = src/libtracker-data

$(addprefix $(BUILD_DIR)/,$(DATA_C:.c=.o) $(QUERY_C:.c=.o)): EXTRA_HEADERS = $(COMMON_HEADERS) src/ontologies $(SPARQL_HEADERS)
$(addprefix $(BUILD_DIR)/,$(SPARQL_C_C:.c=.o) $(SPARQL_VALA_C:.c=.o)): EXTRA_HEADERS = $(COMMON_HEADERS)
$(addprefix $(BUILD_DIR)/,$(BUS_C:.c=.o) $(REMOTE_C:.c=.o) $(FTS_C:.c=.o)): EXTRA_HEADERS = $(COMMON_HEADERS) $(SPARQL_HEADERS)
$(addprefix $(BUILD_DIR)/,$(DIRECT_C:.c=.o)): EXTRA_HEADERS = $(COMMON_HEADERS) $(DATA_HEADERS)
$(BACKEND_OBJECTS): EXTRA_HEADERS = $(COMMON_HEADERS) src/libtracker-remote src/libtracker-bus src/libtracker-direct

$(BUILD_DIR)/%.o: %.c
	@mkdir -p "$(dir $@)"
	$(CC) -I"$(dir $<)" -I"$(patsubst %/generated/,%/,$(dir $<))" \
	    $(addprefix -I,$(EXTRA_HEADERS)) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c "$<" -o "$@"

-include $(OBJECTS:.o=.d)
