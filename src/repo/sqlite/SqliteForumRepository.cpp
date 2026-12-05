#include "repo/sqlite/SqliteForumRepository.hpp"
#include "db/sqlite/SqliteStmt.hpp"

namespace {

constexpr const char* kSelect =
    "SELECT id,name,description,sort_order,post_role_min,thread_count,"
    "post_count,is_deleted,created_at,updated_at FROM forums WHERE ";

Forum mapForum(SqliteStmt& s) {
    Forum f;
    f.id          = s.colInt64(0);
    f.name        = s.colText(1);
    f.description = s.colText(2);
    f.sortOrder   = s.colInt(3);
    f.postRoleMin = s.colInt(4);
    f.threadCount = s.colInt64(5);
    f.postCount   = s.colInt64(6);
    f.isDeleted   = s.colInt(7);
    f.createdAt   = s.colInt64(8);
    f.updatedAt   = s.colInt64(9);
    return f;
}

} // namespace

int64_t SqliteForumRepository::create(const Forum& f, ITransaction*) {
    SqliteStmt s(db_,
        "INSERT INTO forums(name,description,sort_order,post_role_min,"
        "thread_count,post_count,is_deleted,created_at,updated_at) "
        "VALUES(?,?,?,?,0,0,0,?,?)");
    s.bindText(1, f.name)
     .bindText(2, f.description)
     .bindInt(3, f.sortOrder)
     .bindInt(4, f.postRoleMin)
     .bindInt64(5, f.createdAt)
     .bindInt64(6, f.updatedAt);
    s.stepDone();
    return sqlite3_last_insert_rowid(db_);
}

std::optional<Forum> SqliteForumRepository::findById(int64_t id) {
    SqliteStmt s(db_, std::string(kSelect) + "id=? AND is_deleted=0");
    s.bindInt64(1, id);
    if (!s.stepRow()) return std::nullopt;
    return mapForum(s);
}

std::optional<Forum> SqliteForumRepository::findByName(const std::string& name) {
    SqliteStmt s(db_, std::string(kSelect) + "name=? AND is_deleted=0");
    s.bindText(1, name);
    if (!s.stepRow()) return std::nullopt;
    return mapForum(s);
}

std::vector<Forum> SqliteForumRepository::listAll() {
    SqliteStmt s(db_, std::string(kSelect) +
        "is_deleted=0 ORDER BY sort_order ASC, id ASC");
    std::vector<Forum> out;
    while (s.stepRow()) out.push_back(mapForum(s));
    return out;
}

bool SqliteForumRepository::update(const Forum& f, ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE forums SET name=?,description=?,sort_order=?,post_role_min=?,"
        "updated_at=? WHERE id=? AND is_deleted=0");
    s.bindText(1, f.name)
     .bindText(2, f.description)
     .bindInt(3, f.sortOrder)
     .bindInt(4, f.postRoleMin)
     .bindInt64(5, f.updatedAt)
     .bindInt64(6, f.id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteForumRepository::softDelete(int64_t id, ITransaction*) {
    SqliteStmt s(db_, "UPDATE forums SET is_deleted=1 WHERE id=? AND is_deleted=0");
    s.bindInt64(1, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}

bool SqliteForumRepository::incrThreadCount(int64_t id, int delta, ITransaction*) {
    SqliteStmt s(db_,
        "UPDATE forums SET thread_count=thread_count+?,post_count=post_count+? "
        "WHERE id=?");
    s.bindInt(1, delta).bindInt(2, delta).bindInt64(3, id);
    s.stepDone();
    return sqlite3_changes(db_) == 1;
}