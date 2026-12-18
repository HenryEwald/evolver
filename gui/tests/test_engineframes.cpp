// gui/tests/test_engineframes.cpp
// Architecture E2: element-page correlation and stale geometry transactions,
// fed to Engine's frame handlers without a process or a socket.
#include "unit.h"
#include "engine.h"
#include "elementread.h"
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>

struct EngineFrameTest {
    Engine &e;
    quint64 sequence = 0;
    explicit EngineFrameTest(Engine &engine) : e(engine) { e.session = "s"; e.negotiated = true; }
    bool control(const QString &type, QJsonObject fields, const QJsonObject &payload = {}) {
        fields.insert("protocol_version", 1);
        fields.insert("message_type", type);
        fields.insert("session_id", "s");
        fields.insert("sequence", QString::number(++sequence));
        fields.insert("payload", payload);
        const auto text = QJsonDocument(fields).toJson(QJsonDocument::Compact);
        cJSON *j = cJSON_Parse(text.constData());
        const bool ok = j && e.event(j);
        cJSON_Delete(j);
        return ok;
    }
    bool chunk(quint64 g, quint64 snapshot, quint32 index, quint32 count, const QByteArray &data) {
        QByteArray frame;
        auto be = [&frame](quint64 v, int bytes) {
            for (int i = bytes - 1; i >= 0; --i) frame.append(char((v >> (8 * i)) & 0xff));
        };
        be(++sequence, 8); be(g, 8); be(snapshot, 8); be(index, 4); be(count, 4);
        frame.append(data);
        return e.geometryChunk(reinterpret_cast<const unsigned char *>(frame.constData()), size_t(frame.size()));
    }
    static QJsonObject ids(quint64 g, quint64 revision, quint64 request = 0) {
        return {{"model_generation", QString::number(g)}, {"state_revision", QString::number(revision)},
                {"request_id", QString::number(request)}};
    }
    bool invalidate(quint64 g) { return control("state_invalidated", ids(g, 0)); }
    bool state(quint64 g, quint64 revision, quint64 request = 0, const QJsonObject &page = {}) {
        QJsonObject values{{"model_present", true}};
        if (!page.isEmpty()) values.insert("element_page", page);
        return control("state_snapshot", ids(g, revision, request),
                       {{"state", "READY_MAIN"}, {"values", values}, {"real_format", QJsonObject()}});
    }
    bool begin(quint64 g, quint64 revision, quint64 view, quint64 snapshot, int chunks, int bytes) {
        auto fields = ids(g, revision);
        fields.insert("geometry_revision", QString::number(view));
        fields.insert("snapshot_id", QString::number(snapshot));
        return control("geometry_begin", fields,
                       {{"chunk_count", QString::number(chunks)}, {"byte_count", QString::number(bytes)},
                        {"encoding", "evolver-primitives-v2"}, {"manifest", QJsonObject()}});
    }
    bool end(quint64 g, quint64 revision, quint64 view, quint64 snapshot) {
        auto fields = ids(g, revision);
        fields.insert("geometry_revision", QString::number(view));
        fields.insert("snapshot_id", QString::number(snapshot));
        return control("geometry_end", fields);
    }
    bool diagnostic() {
        QJsonObject fields{{"execution_id", "0"}, {"request_id", QString::number(e.request)}};
        return control("diagnostic", fields, {{"severity", "warning"}, {"code", "x"}, {"text", "between chunks"}});
    }
    // Two chunks of four bytes each, as one transaction.
    bool transaction(quint64 g, quint64 revision, quint64 view, quint64 snapshot) {
        return begin(g, revision, view, snapshot, 2, 8) && chunk(g, snapshot, 0, 2, "abcd") &&
               chunk(g, snapshot, 1, 2, "efgh") && end(g, revision, view, snapshot);
    }
    bool pending() const { return e.tx.open; }
    bool discarding() const { return e.tx.discard; }
    void tick() { e.frameTick(); }
    void eof() { e.geometryAtEof(); }
    bool writeOnTime(qint64 queued) { return e.writeOnTime(queued); }
    quint64 writeProgressAt() const { return e.writeProgressAt; }
    bool send() { return e.send("cancel_request", {}); }
    void clock(std::function<quint64()> f) { e.clock = std::move(f); }
    // A boundary with model counts and total energy, as the engine publishes them.
    bool counted(quint64 g, quint64 revision, int facets, const QString &energy) {
        QJsonObject counts{{"vertices", "1"}, {"edges", "1"}, {"facets", QString::number(facets)}, {"bodies", "1"}};
        QJsonObject values{{"model_present", true}, {"counts", counts}, {"total_energy", energy}};
        return control("state_snapshot", ids(g, revision),
                       {{"state", "READY_MAIN"}, {"values", values}, {"real_format", QJsonObject()}});
    }
    // One-chunk final or provisional (D-204) picture.
    bool picture(quint64 g, quint64 revision, quint64 view, quint64 snapshot, bool provisional = false) {
        auto fields = ids(g, revision);
        fields.insert("geometry_revision", QString::number(view));
        fields.insert("snapshot_id", QString::number(snapshot));
        QJsonObject payload{{"chunk_count", "1"}, {"byte_count", "4"},
                            {"encoding", "evolver-primitives-v2"}, {"manifest", QJsonObject()}};
        if (provisional) payload.insert("provisional", true);
        return control("geometry_begin", fields, payload) && chunk(g, snapshot, 0, 1, "abcd") &&
               end(g, revision, view, snapshot);
    }
    bool connectTransport() {
        if(!e.server.listen(QHostAddress::LocalHost)) return false;
        e.socket=new QTcpSocket(&e);
        e.socket->connectToHost(QHostAddress::LocalHost,e.server.serverPort());
        return e.socket->waitForConnected(2000);
    }
    void disconnectTransport() { e.socket->abort(); }
    void ready() { e.ready = true; }
    void queueStderr(bool pending) { e.drainScheduled[1] = pending; }
};

UNIT_SUITE(commandDrain)
{
    Engine engine(nullptr);
    EngineFrameTest t(engine);
    auto capture = std::make_shared<CommandCapture>();
    engine.capture = capture;
    t.queueStderr(true);
    QEventLoop loop;
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, &loop, &QEventLoop::quit);
    guard.start(5000);
    int replies = 0;
    engine.afterCommandDrain(&loop, [&] { ++replies; loop.quit(); });
    loop.exec();
    u.check(replies == 1 && capture->err.truncated && !capture->out.truncated,
            "a stalled drain replies with only the outstanding stream marked truncated");

    auto next = std::make_shared<CommandCapture>();
    engine.capture = next;
    bool released = false;
    QTimer::singleShot(200, &loop, [&] { t.queueStderr(false); released = true; });
    guard.start(5000);
    engine.afterCommandDrain(&loop, [&] { ++replies; loop.quit(); });
    loop.exec();
    u.check(released && replies == 2 && !next->err.truncated,
            "a queued drain can finish after the initial allowance without inheriting truncation");
}

UNIT_SUITE(engineFrames)
{
    {
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        u.check(t.invalidate(1) && t.state(1, 1), "generation 1 revision 1 is published");
        u.check(t.transaction(1, 1, 1, 1) && engine.haveGeometry && engine.geometrySnapshot == 1 &&
                engine.geometryBytes == "abcdefgh", "a well-formed transaction publishes its bytes");
        const auto stale = engine.staleGeometry;
        u.check(t.transaction(1, 1, 1, 2) && engine.geometrySnapshot == 1 && engine.staleGeometry == stale + 1 &&
                !t.pending(), "a stale transaction (same geometry revision) is read to its end and dropped, not terminal");
        u.check(t.begin(1, 1, 2, 3, 2, 8) && t.chunk(1, 3, 0, 2, "ijkl") && t.diagnostic() &&
                t.chunk(1, 3, 1, 2, "mnop") && t.end(1, 1, 2, 3) && engine.geometrySnapshot == 3 &&
                engine.geometryBytes == "ijklmnop", "a diagnostic between chunks is allowed");
        u.check(t.begin(1, 1, 3, 4, 2, 8) && t.chunk(1, 4, 0, 2, "qrst") && t.state(1, 2) &&
                t.chunk(1, 4, 1, 2, "uvwx") && t.end(1, 1, 3, 4) && engine.geometrySnapshot == 3 &&
                !t.pending(), "a newer state between chunks overtakes the frame: dropped at its end");
        u.check(t.begin(1, 2, 4, 5, 2, 8) && t.chunk(1, 5, 0, 2, "abcd") && t.invalidate(2) &&
                t.chunk(1, 5, 1, 2, "efgh") && t.end(1, 2, 4, 5) && !engine.haveGeometry && !t.pending(),
                "invalidation discards a pending frame; its remaining chunks are consumed");
        u.check(t.state(2, 1) && t.begin(2, 1, 1, 6, 2, 8) && t.chunk(2, 6, 0, 2, "abcd") &&
                !t.chunk(2, 6, 0, 2, "abcd"), "a duplicate chunk index stays terminal");
    }
    {
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        t.invalidate(1); t.state(1, 1);
        u.check(t.begin(1, 1, 1, 1, 2, 8) && t.chunk(1, 1, 0, 2, "abcd") && !t.end(1, 1, 1, 1),
                "a truncated transfer (end before the last chunk) stays terminal");
    }
    {
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        t.invalidate(1); t.state(1, 1);
        u.check(t.begin(1, 0, 1, 1, 2, 8) && t.pending() && t.chunk(1, 1, 0, 2, "abcd") &&
                !t.chunk(1, 1, 1, 2, "efghi"), "an oversized chunk of a stale transaction stays terminal");
    }
    {
        // Late element reply A after B at the same revision.
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        t.ready();
        int frames=0,accepted=0,failures=0;
        engine.status=[&](const QString &status) { failures+=status.startsWith("FAILED"); };
        engine.controlSent=[&](const QJsonObject &) { ++frames; t.disconnectTransport(); };
        u.check(t.connectTransport() && !engine.submit(QString(20000,'x'),[&] { ++accepted; }) &&
                frames==1 && accepted==0 && failures==1 && engine.failed && !engine.ready,
                "disconnect between input chunks fails once without accepting the command");
    }
    {
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        u.check(t.connectTransport(),"element queries have a writable transport");
        t.invalidate(1); t.state(1, 1); t.ready();
        u.check(engine.queryElements({{"type", "vertex"}}), "query A is accepted");
        const auto a = engine.requestId();
        engine.expireElementRequest(a);   // its consumer timed out
        u.check(engine.queryElements({{"type", "edge"}}), "query B is accepted");
        const auto b = engine.requestId();
        const auto pages = engine.elementPages;
        u.check(t.state(1, 1, a, {{"type", "vertex"}}) && engine.elementPages == pages &&
                engine.stateRequest == 0 && !engine.stateValues.contains("element_page"),
                "the late reply to expired A keeps its boundary but contributes no page");
        u.check(t.state(1, 1, b, {{"type", "edge"}}) && engine.elementPages == pages + 1 &&
                engine.elementPageRequest == b && engine.stateRequest == b &&
                engine.elementPage.value("type").toString() == "edge", "B's reply is B's page");
        u.check(t.state(1, 1, 0) && engine.stateRequest == 0 && engine.elementPageRequest == b,
                "an unsolicited boundary answers no request and keeps the last page's request");
    }
    {
        // T4 (FIX-091): refine then a syntax error, autodisplay on. The
        // boundary moves the state from 24 to 96 facets and publishes no
        // picture, so the 24-facet picture is historical and refuses picks.
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        t.invalidate(1);
        u.check(t.counted(1, 1, 24, "6.0") && t.picture(1, 1, 1, 1), "the 24-facet picture is published");
        const auto shown = engine.publishedPicture();
        u.check(shown.isSet() && !shown.fingerprint.isEmpty() && engine.pictureStaleReason(shown).isEmpty(),
                "a final picture of the current state is current");
        u.check(t.counted(1, 2, 24, "6.0") && engine.pictureStaleReason(shown).isEmpty(),
                "a print (new revision, same counts and energy) keeps the picture current");
        u.check(t.counted(1, 3, 96, "6.0") && !engine.pictureStaleReason(shown).isEmpty(),
                "refine then a syntax error (96 facets, no picture) makes the picture historical");
        u.check(t.counted(1, 4, 96, "6.0") && !engine.pictureStaleReason(shown).isEmpty(),
                "a later dump or print does not restore the old picture");
        u.check(t.picture(1, 4, 2, 2), "the next display publishes a 96-facet picture");
        const auto next = engine.publishedPicture();
        u.check(engine.pictureStaleReason(next).isEmpty() && !engine.pictureStaleReason(shown).isEmpty(),
                "the first new picture is current; the old one stays historical");
        u.check(t.counted(1, 5, 96, "5.9") && !engine.pictureStaleReason(next).isEmpty(),
                "a move with display off (energy changed, no picture) makes it historical");
        u.check(t.invalidate(2) && t.counted(2, 1, 96, "5.9") && !engine.pictureStaleReason(next).isEmpty(),
                "a picture of an earlier model is historical even with equal counts");
        u.check(t.picture(2, 1, 1, 1) && engine.pictureStaleReason(engine.publishedPicture()).isEmpty(),
                "a new model's first picture is current");
    }
    {
        // Stop after one provisional frame (D-204): the frame shows a surface
        // between boundaries, so it vouches for no state fingerprint.
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        t.invalidate(1);
        u.check(t.counted(1, 1, 24, "6.0") && t.picture(1, 1, 1, 1) && t.picture(1, 1, 2, 2, true) &&
                engine.geometryProvisional, "a provisional frame is shown during the run");
        const auto live = engine.publishedPicture();
        u.check(live.fingerprint.isEmpty() && engine.pictureStaleReason(live).isEmpty(),
                "during the run the live frame is the run's picture");
        u.check(t.counted(1, 2, 24, "6.0") && !engine.pictureStaleReason(live).isEmpty(),
                "after Stop with no final frame the live frame is historical, even at equal counts");
    }
    {
        // Failure before any picture: nothing to refuse.
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        t.invalidate(1);
        u.check(t.counted(1, 1, 24, "6.0") && !engine.publishedPicture().isSet() &&
                engine.pictureStaleReason(engine.publishedPicture()).isEmpty(),
                "no picture yet has no stale reason and no identity");
    }
    {
        // T1 (FIX-084): only the Inspector read's own reply settles it. The
        // desktop's decision (ElementRead::settle) is fed Engine's fields
        // after each publication, the way Shell::applyElementPage reads them.
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        u.check(t.connectTransport(), "Inspector reads have a writable transport");
        t.invalidate(1); t.state(1, 1); t.ready();
        auto applied = engine.elementPages;
        auto look = [&](quint64 waiting, bool generationMoved = false) {
            ElementRead::Publication p;
            p.ready = engine.ready; p.newPage = engine.elementPages != applied;
            p.pageRequest = engine.elementPageRequest; p.stateRequest = engine.stateRequest;
            p.engineGone = engine.failed || engine.finished; p.generationMoved = generationMoved;
            applied = engine.elementPages;
            return ElementRead::settle(waiting, p);
        };
        u.check(engine.queryElements({{"type", "vertex"}}), "read A is issued");
        const auto a = engine.requestId();
        u.check(t.state(1, 2, 0) && look(a) == ElementRead::Outcome::Pending,
                "an unrelated ready snapshot between issue and reply leaves A pending");
        u.check(t.control("protocol_error", EngineFrameTest::ids(1, 2), {{"code", "busy"}}) &&
                look(a) == ElementRead::Outcome::Pending,
                "an untagged refusal leaves A to its deadline, not to a guess");
        u.check(t.state(1, 2, a, {{"type", "vertex"}}) && look(a) == ElementRead::Outcome::Applied,
                "A's own page settles A");
        t.ready();
        u.check(engine.queryElements({{"type", "edge"}}), "read B is issued");
        const auto b = engine.requestId();
        u.check(t.state(1, 2, b) && look(b) == ElementRead::Outcome::AnsweredWithoutPage,
                "B's own reply without a page settles B");
        t.ready();
        u.check(engine.queryElements({{"type", "facet"}}), "read C is issued");
        const auto c = engine.requestId();
        u.check(t.state(1, 2, c + 7, {{"type", "edge"}}) && look(c) == ElementRead::Outcome::Foreign,
                "another client's page is foreign and C still waits");
        u.check(look(c) == ElementRead::Outcome::Pending, "the same publication seen again changes nothing");
        u.check(look(c, true) == ElementRead::Outcome::Retired && look(0, true) == ElementRead::Outcome::Pending,
                "a new generation retires the pending read; with none pending there is nothing to retire");
        engine.expireElementRequest(c);
        const auto pages = engine.elementPages;
        u.check(t.state(1, 2, c, {{"type", "facet"}}) && engine.elementPages == pages && engine.stateRequest == 0,
                "a late reply to a read retired by its deadline contributes no page");
    }
    {
        // T1 step 2: one read in flight per connection, settled once.
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        u.check(t.connectTransport(), "the read slot has a writable transport");
        t.invalidate(1); t.state(1, 1); t.ready();
        u.check(engine.queryElements({{"type", "vertex"}}) && engine.readPending(), "read A takes the slot");
        const auto a = engine.requestId();
        u.check(!engine.queryState() && !engine.queryElements({{"type", "edge"}}) &&
                !engine.queryElements({{"type", "edge"}}, false) && engine.requestId() == a,
                "a second read (Refresh, page or binding) is refused locally and consumes no request ID");
        u.check(t.state(1, 2, 0) && engine.pendingReadRequest() == a,
                "an unrelated boundary keeps A in the slot");
        u.check(t.control("protocol_error", EngineFrameTest::ids(1, 2), {{"code", "busy"}}) &&
                engine.pendingReadRequest() == a, "an untagged refusal is not guessed to be A's");
        u.check(t.control("protocol_error", EngineFrameTest::ids(1, 2, a), {{"code", "busy"}}) &&
                !engine.readPending(), "A's own tagged refusal settles A");
        t.ready();
        u.check(engine.queryState(), "the next read is accepted after a refusal");
        const auto b = engine.requestId();
        u.check(!engine.expireOverdueRead(Engine::readDeadlineMs - 1) && engine.pendingReadRequest() == b,
                "just before the deadline B still holds the slot");
        u.check(engine.expireOverdueRead(Engine::readDeadlineMs) && !engine.readPending() &&
                engine.overdueReads == 1, "at the deadline B is retired once");
        u.check(!engine.expireOverdueRead(Engine::readDeadlineMs), "an empty slot has nothing to retire");
        t.ready();
        u.check(engine.queryElements({{"type", "facet"}}), "read C is accepted after the deadline");
        const auto c = engine.requestId();
        const auto pages = engine.elementPages;
        u.check(t.state(1, 3, b) && engine.stateRequest == 0 && engine.pendingReadRequest() == c,
                "B's late reply is consumed as a boundary and leaves C waiting");
        u.check(t.state(1, 3, c, {{"type", "facet"}}) && engine.elementPages == pages + 1 &&
                engine.elementPageRequest == c && !engine.readPending(), "C's own page settles C");
        t.ready();
        u.check(engine.queryElements({{"type", "edge"}}), "read D is issued");
        engine.expireElementRequest(engine.requestId());
        t.ready();
        u.check(!engine.readPending() && engine.queryState(), "a consumer's retirement frees the slot");
        for (quint64 i = 1; i <= 200; ++i) engine.expireElementRequest(1000 + i);
        u.check(engine.expiredElementCount() <= 64, "retired IDs stay bounded");
        // T1 step 3: a consumer's timeout on any read frees the slot at once.
        t.state(1, 4, engine.requestId()); t.ready();
        u.check(engine.queryState(), "state read E is issued");
        const auto e = engine.requestId();
        const auto expiredBefore = engine.expiredElementCount();
        engine.retireRead(e);
        u.check(!engine.readPending() && engine.overdueReads == 1,
                "a state read's consumer timeout frees the slot without the Engine deadline");
        t.ready();
        u.check(engine.queryElements({{"type", "vertex"}}), "the next read is accepted at once");
        const auto f = engine.requestId();
        u.check(t.state(1, 5, f, {{"type", "vertex"}}) && !engine.readPending(), "its own page settles it");
        const auto counted = engine.expiredElementCount();
        engine.retireRead(f);
        engine.retireRead(e);
        u.check(engine.expiredElementCount() == counted && counted >= expiredBefore,
                "retiring an answered or already retired read changes nothing");
    }
    {
        // T1 step 3: the numerical profile read, settled once by its consumer.
        Engine engine(nullptr);
        EngineFrameTest t(engine);
        u.check(t.connectTransport(), "the numerical read has a writable transport");
        t.invalidate(1); t.state(1, 1); t.ready();
        engine.stateValues["capabilities"] = QJsonObject{{"state_numerical_details", true}};
        int delivered = 0;
        engine.numericalStateReceived = [&](QJsonObject, QString) { ++delivered; };
        u.check(engine.queryNumericalState() && engine.readPending(), "numerical read N takes the slot");
        const auto n = engine.requestId();
        engine.retireRead(n);
        u.check(!engine.readPending(), "N's consumer timeout frees the slot");
        t.ready();
        u.check(engine.queryState(), "the next read is accepted at once after N");
        const auto s = engine.requestId();
        u.check(t.state(1, 2, s) && !engine.readPending(), "the state read settles normally");
        u.check(delivered == 0, "nothing is delivered to the numerical consumer that gave up");
    }
    // T2: the geometry transaction holds 10 s absolute from geometry_begin,
    // on receive and on the frame timer, for stale transactions as well.
    struct Clocked {
        Engine engine{nullptr};
        EngineFrameTest t{engine};
        quint64 now = 50000;
        QString reason;
        Clocked() {
            t.clock([this] { return now; });
            engine.status = [this](const QString &s) { if (s.startsWith("FAILED")) reason = s; };
            t.invalidate(1); t.state(1, 1);
        }
    };
    {
        Clocked c;
        u.check(c.t.begin(1, 1, 1, 1, 2, 8) && c.t.chunk(1, 1, 0, 2, "abcd"), "transaction begins at 50 000 ms");
        c.now += 9999; c.t.tick();
        u.check(c.t.pending() && !c.engine.failed, "a framed pause just before the deadline keeps it open");
        u.check(c.t.chunk(1, 1, 1, 2, "efgh") && c.t.end(1, 1, 1, 1) && c.engine.geometrySnapshot == 1 &&
                !c.engine.failed, "chunk and end just before the deadline publish");
    }
    {
        Clocked c;
        u.check(c.t.begin(1, 1, 1, 1, 2, 8) && c.t.chunk(1, 1, 0, 2, "abcd"), "second transaction begins");
        c.now += 10000; c.t.tick();
        u.check(c.engine.failed && !c.t.pending() && !c.engine.haveGeometry &&
                c.reason == "FAILED: Geometry transaction did not end within 10 seconds",
                "a fully framed pause reaching the deadline fails on the timer tick with its reason");
    }
    {
        Clocked c;
        u.check(c.t.begin(1, 1, 1, 1, 2, 8) && c.t.chunk(1, 1, 0, 2, "abcd") &&
                c.t.chunk(1, 1, 1, 2, "efgh"), "all chunks arrive in time");
        c.now += 10000;
        u.check(!c.t.end(1, 1, 1, 1) && c.engine.failed && !c.engine.haveGeometry &&
                c.reason.contains("did not end within 10 seconds"), "a late end fails on receive and publishes nothing");
    }
    {
        Clocked c;
        u.check(c.t.begin(1, 1, 1, 1, 2, 8) && c.t.chunk(1, 1, 0, 2, "abcd"), "a chunk arrives in time");
        c.now += 10001;
        u.check(!c.t.chunk(1, 1, 1, 2, "efgh") && c.engine.failed && !c.t.pending(),
                "a late chunk fails on receive");
    }
    {
        Clocked c;
        u.check(c.t.transaction(1, 1, 1, 1), "picture 1 is published");
        u.check(c.t.begin(1, 1, 1, 2, 2, 8) && c.t.chunk(1, 2, 0, 2, "abcd") && c.t.discarding(),
                "a stale transaction is being consumed");
        c.now += 10000; c.t.tick();
        u.check(c.engine.failed && !c.t.pending() && c.engine.geometrySnapshot == 1 &&
                c.reason == "FAILED: Stale geometry transaction did not end within 10 seconds",
                "an interrupted stale transaction is bounded too and names itself");
    }
    {
        Clocked c;
        u.check(c.t.begin(1, 1, 1, 1, 2, 8) && c.t.chunk(1, 1, 0, 2, "abcd"), "one complete chunk");
        c.t.eof();
        u.check(c.engine.failed && !c.t.pending() && !c.engine.haveGeometry &&
                c.reason == "FAILED: Engine closed the connection inside a geometry transaction",
                "EOF after a complete chunk but before end fails with its own reason");
    }
    {
        Clocked c;
        c.t.eof(); c.t.tick();
        u.check(!c.engine.failed, "no transaction open: neither EOF check nor tick fails");
    }
    {
        // T2 step 3: queued control bytes that make no progress for 2 s end the
        // session once with a specific reason; nothing queued never times out.
        Clocked c;
        u.check(c.t.connectTransport(), "a writable transport");
        c.now = 70000;
        u.check(c.t.send() && c.t.writeProgressAt() == 70000, "a write into an empty queue starts the progress clock");
        c.now += 1999;
        u.check(c.t.writeOnTime(512) && !c.engine.failed, "1999 ms without progress is still on time");
        u.check(c.t.writeOnTime(0), "an empty queue is never late");
        c.now += 1;
        u.check(!c.t.writeOnTime(512) && c.engine.failed &&
                c.reason == "FAILED: Engine stopped reading control frames: 512 bytes unsent for 2 seconds",
                "2000 ms without progress fails with the unsent byte count");
        u.check(c.t.writeOnTime(512) && c.reason.startsWith("FAILED: Engine stopped reading"), "a failed session is not failed again");
    }
}
