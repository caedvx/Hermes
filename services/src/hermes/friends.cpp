// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends.hpp"

namespace hermes {

struct Friends::Private {};

Friends::Friends(Account&, FixStore&, GymStore&, const QString&) : d_(std::make_unique<Private>()) {}
Friends::~Friends() = default;
bool Friends::signedIn() const { return {}; }
QString Friends::name() const { return {}; }
QString Friends::code() const { return {}; }
std::vector<Friend> Friends::friends() const { return {}; }
std::vector<SharedSession> Friends::feed() const { return {}; }
std::vector<Standing> Friends::board(Measure) const { return {}; }
std::vector<Challenge> Friends::challenges() const { return {}; }
std::vector<Plan> Friends::plans() const { return {}; }
std::vector<Comment> Friends::comments(const QString&) const { return {}; }
bool Friends::busy() const { return {}; }
QString Friends::problem() const { return {}; }
void Friends::refresh() {}
void Friends::loadMore() {}
bool Friends::hasMore() const { return {}; }
void Friends::setName(const QString&) {}
void Friends::renewCode() {}
void Friends::add(const QString&) {}
void Friends::remove(std::int64_t) {}
ShareState Friends::state(const QString&) const { return {}; }
void Friends::shareRun(std::int64_t) {}
void Friends::shareDay(const QString&) {}
void Friends::unshare(const QString&) {}
bool Friends::shareAll() const { return {}; }
void Friends::setShareAll(bool) {}
int Friends::homeCut() const { return 200; }
void Friends::setHomeCut(int) {}
void Friends::clap(const QString&, bool) {}
void Friends::loadComments(const QString&) {}
void Friends::comment(const QString&, const QString&) {}
void Friends::removeComment(const QString&, std::int64_t) {}
void Friends::createChallenge(const QString&, Measure, std::int64_t, std::int64_t) {}
void Friends::joinChallenge(std::int64_t, bool) {}
void Friends::removeChallenge(std::int64_t) {}
void Friends::createPlan(const Plan&) {}
void Friends::joinPlan(std::int64_t, bool) {}
void Friends::removePlan(std::int64_t) {}

}  // namespace hermes
