BACKEND_C = src/libtracker-sparql-backend/generated/tracker-backend.c

BUS_C = src/libtracker-bus/generated/tracker-array-cursor.c \
    src/libtracker-bus/generated/tracker-bus-fd-cursor.c \
    src/libtracker-bus/generated/tracker-bus.c \
    src/libtracker-bus/generated/tracker-namespace.c

COMMON_C = src/libtracker-common/tracker-date-time.c \
    src/libtracker-common/tracker-dbus.c \
    src/libtracker-common/tracker-domain-ontology.c \
    src/libtracker-common/tracker-enum-types.c \
    src/libtracker-common/tracker-file-utils.c \
    src/libtracker-common/tracker-ioprio.c \
    src/libtracker-common/tracker-language.c \
    src/libtracker-common/tracker-locale.c \
    src/libtracker-common/tracker-log.c \
    src/libtracker-common/tracker-parser-libicu.c \
    src/libtracker-common/tracker-parser-utils.c \
    src/libtracker-common/tracker-sched.c \
    src/libtracker-common/tracker-type-utils.c \
    src/libtracker-common/tracker-utils.c

DATA_C = src/libtracker-data/tracker-class.c \
    src/libtracker-data/tracker-collation.c \
    src/libtracker-data/tracker-crc32.c \
    src/libtracker-data/tracker-data-backup.c \
    src/libtracker-data/tracker-data-enum-types.c \
    src/libtracker-data/tracker-data-manager.c \
    src/libtracker-data/tracker-data-query.c \
    src/libtracker-data/tracker-data-update.c \
    src/libtracker-data/tracker-db-backup.c \
    src/libtracker-data/tracker-db-config.c \
    src/libtracker-data/tracker-db-interface-sqlite.c \
    src/libtracker-data/tracker-db-interface.c \
    src/libtracker-data/tracker-db-journal.c \
    src/libtracker-data/tracker-db-manager.c \
    src/libtracker-data/tracker-namespace.c \
    src/libtracker-data/tracker-ontologies.c \
    src/libtracker-data/tracker-ontology.c \
    src/libtracker-data/tracker-property.c \
    src/libtracker-data/tracker-sparql-parser.c \
    src/libtracker-data/tracker-sparql-types.c \
    src/libtracker-data/tracker-sparql.c \
    src/libtracker-data/tracker-string-builder.c \
    src/libtracker-data/tracker-uuid.c \
    src/libtracker-data/tracker-vtab-triples.c \
    src/ontologies/tracker_gresources.c

DIRECT_C = src/libtracker-direct/tracker-direct-statement.c \
    src/libtracker-direct/tracker-direct.c

FTS_C = src/libtracker-fts/tracker-fts-config.c \
    src/libtracker-fts/tracker-fts-tokenizer.c \
    src/libtracker-fts/tracker-fts.c

GVDB_C = src/gvdb/gvdb-builder.c \
    src/gvdb/gvdb-reader.c

QUERY_C = src/libtracker-data/generated/tracker-sparql-scanner.c \
    src/libtracker-data/generated/tracker-turtle-reader.c \
    src/libtracker-data/generated/tracker-vala-namespace.c

REMOTE_C = src/libtracker-remote/generated/tracker-json-cursor.c \
    src/libtracker-remote/generated/tracker-remote.c \
    src/libtracker-remote/generated/tracker-xml-cursor.c

SPARQL_C_C = src/libtracker-sparql/tracker-namespace-manager.c \
    src/libtracker-sparql/tracker-notifier.c \
    src/libtracker-sparql/tracker-resource.c \
    src/libtracker-sparql/tracker-sparql-enum-types.c \
    src/libtracker-sparql/tracker-uri.c \
    src/libtracker-sparql/tracker-version.c

SPARQL_VALA_C = src/libtracker-sparql/generated/tracker-builder.c \
    src/libtracker-sparql/generated/tracker-connection.c \
    src/libtracker-sparql/generated/tracker-cursor.c \
    src/libtracker-sparql/generated/tracker-namespace.c \
    src/libtracker-sparql/generated/tracker-statement.c \
    src/libtracker-sparql/generated/tracker-utils.c

