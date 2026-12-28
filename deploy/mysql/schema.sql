-- MaintFlow shared workspace, MySQL 8.4. Select a new empty database before
-- running this file in mysql batch mode. Stop on the first error (no --force).
-- DDL commits implicitly. Publish the workspace identifier only at the end.
SET NAMES utf8mb4;

-- This guard lives only in the installation connection. Fail before creating
-- persistent objects if the administrator selected an occupied database.
CREATE TEMPORARY TABLE mybase_install_guard (
    existing_tables BIGINT NOT NULL,
    CONSTRAINT mybase_requires_empty_database CHECK (existing_tables = 0)
) ENGINE=InnoDB;
INSERT INTO mybase_install_guard (existing_tables)
    SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = DATABASE();

-- Times are signed Unix milliseconds to match QDateTime and the local store.
CREATE TABLE notes (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    title TEXT NOT NULL,
    content LONGTEXT NOT NULL,
    created_time BIGINT NOT NULL,
    modified_time BIGINT NOT NULL,
    is_deleted TINYINT NOT NULL DEFAULT 0 CHECK (is_deleted IN (0, 1)),
    deleted_time BIGINT NOT NULL DEFAULT 0,
    is_encrypted TINYINT NOT NULL DEFAULT 0 CHECK (is_encrypted IN (0, 1)),
    encryption_iv VARCHAR(255) NOT NULL DEFAULT '',
    revision BIGINT NOT NULL DEFAULT 1 CHECK (revision > 0),
    INDEX idx_notes_list (is_encrypted, is_deleted, created_time),
    INDEX idx_notes_trash (is_deleted, deleted_time),
    INDEX idx_notes_modified (modified_time),
    INDEX idx_notes_title (title(191)),
    FULLTEXT INDEX ft_notes (title, content) WITH PARSER ngram
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE tags (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    name VARCHAR(512) NOT NULL UNIQUE,
    parent_id BIGINT DEFAULT NULL,
    created_time BIGINT NOT NULL,
    sort_order INT NOT NULL DEFAULT 0,
    INDEX idx_tags_parent (parent_id, sort_order),
    FOREIGN KEY (parent_id) REFERENCES tags(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_bin;

CREATE TABLE note_tags (
    note_id BIGINT NOT NULL,
    tag_id BIGINT NOT NULL,
    created_time BIGINT NOT NULL,
    PRIMARY KEY (note_id, tag_id),
    INDEX idx_note_tags_tag (tag_id, note_id),
    FOREIGN KEY (note_id) REFERENCES notes(id) ON DELETE CASCADE,
    FOREIGN KEY (tag_id) REFERENCES tags(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE note_templates (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    name VARCHAR(512) NOT NULL UNIQUE,
    content LONGTEXT NOT NULL,
    is_builtin TINYINT NOT NULL DEFAULT 0 CHECK (is_builtin IN (0, 1)),
    modified_time BIGINT NOT NULL,
    description TEXT NOT NULL DEFAULT (''),
    category TEXT NOT NULL DEFAULT (''),
    variables_json LONGTEXT NOT NULL DEFAULT ('{}'),
    created_time BIGINT NOT NULL DEFAULT 0
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_bin;

CREATE TABLE bookmarks (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    note_id BIGINT NOT NULL,
    label TEXT NOT NULL DEFAULT (''),
    `position` INT NOT NULL,
    anchor TEXT NOT NULL DEFAULT (''),
    content_fingerprint VARCHAR(255) NOT NULL DEFAULT '',
    created_time BIGINT NOT NULL,
    INDEX idx_bookmarks_note (note_id, created_time),
    FOREIGN KEY (note_id) REFERENCES notes(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE note_revisions (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    note_id BIGINT NOT NULL,
    title TEXT NOT NULL,
    content LONGTEXT NOT NULL,
    created_time BIGINT NOT NULL,
    INDEX idx_note_revisions_note_time (note_id, created_time, id),
    FOREIGN KEY (note_id) REFERENCES notes(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Every write advances the concurrency token. Use byte comparisons for history
-- so changes in case, accents or trailing spaces survive the search collation.
DELIMITER $$
CREATE TRIGGER notes_revision_before_update
BEFORE UPDATE ON notes FOR EACH ROW
BEGIN
    SET NEW.revision = OLD.revision + 1;
    IF OLD.is_encrypted = 0 AND NEW.is_encrypted = 1 THEN
        DELETE FROM note_revisions WHERE note_id = OLD.id;
    ELSEIF OLD.is_encrypted = 0 AND NEW.is_encrypted = 0 AND
           (CAST(OLD.title AS BINARY) <> CAST(NEW.title AS BINARY) OR
            CAST(OLD.content AS BINARY) <> CAST(NEW.content AS BINARY)) THEN
        INSERT INTO note_revisions (note_id, title, content, created_time)
        VALUES (OLD.id, OLD.title, OLD.content, UNIX_TIMESTAMP(CURRENT_TIMESTAMP(3)) * 1000);
    END IF;
END$$
DELIMITER ;

CREATE TABLE work_orders (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    equipment VARCHAR(64) NOT NULL,
    fault_code VARCHAR(64) NOT NULL DEFAULT '',
    symptom VARCHAR(500) NOT NULL,
    reporter VARCHAR(64) NOT NULL,
    priority TINYINT NOT NULL CHECK (priority BETWEEN 0 AND 2),
    status TINYINT NOT NULL DEFAULT 0 CHECK (status BETWEEN 0 AND 3),
    owner VARCHAR(64) NOT NULL DEFAULT '',
    cause TEXT NOT NULL DEFAULT (''),
    solution TEXT NOT NULL DEFAULT (''),
    reviewer VARCHAR(64) NOT NULL DEFAULT '',
    verification TEXT NOT NULL DEFAULT (''),
    created_time BIGINT NOT NULL,
    updated_time BIGINT NOT NULL,
    closed_time BIGINT NOT NULL DEFAULT 0,
    source_id BIGINT DEFAULT NULL,
    note_id BIGINT DEFAULT NULL UNIQUE,
    revision INT NOT NULL DEFAULT 1 CHECK (revision > 0),
    INDEX idx_work_queue ((status = 3), priority DESC, updated_time DESC, id DESC),
    INDEX idx_work_equipment (equipment, status, closed_time),
    INDEX idx_work_fault (fault_code, status, closed_time),
    INDEX idx_work_source (source_id),
    FOREIGN KEY (source_id) REFERENCES work_orders(id),
    FOREIGN KEY (note_id) REFERENCES notes(id) ON DELETE SET NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_as_ci;

CREATE TABLE work_order_events (
    id BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY,
    order_id BIGINT NOT NULL,
    action TINYINT NOT NULL CHECK (action BETWEEN 0 AND 5),
    actor VARCHAR(64) NOT NULL,
    details TEXT NOT NULL DEFAULT (''),
    event_time BIGINT NOT NULL,
    INDEX idx_work_history (order_id, id),
    FOREIGN KEY (order_id) REFERENCES work_orders(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Keep this marker last. Client accounts only need SELECT on this table.
CREATE TABLE mybase_schema (
    id TINYINT NOT NULL DEFAULT 1 PRIMARY KEY CHECK (id = 1),
    version INT NOT NULL,
    indexed_token_size TINYINT NOT NULL CHECK (indexed_token_size BETWEEN 0 AND 10),
    workspace_id CHAR(36) CHARACTER SET ascii NOT NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- A custom stopword list may omit arbitrary grams. Zero requests literal filtering.
INSERT INTO mybase_schema (version, workspace_id, indexed_token_size)
SELECT 1, UUID(), IF(COALESCE(@@GLOBAL.innodb_ft_server_stopword_table, '') = ''
                     AND COALESCE(@@SESSION.innodb_ft_user_stopword_table, '') = '',
                     @@GLOBAL.ngram_token_size, 0);
