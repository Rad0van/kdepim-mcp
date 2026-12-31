// SPDX-License-Identifier: LGPL-3.0-or-later
// akpim: a small JSON command-line bridge to Akonadi.
//
//   akpim <command>        request JSON object on stdin, result JSON on stdout
//
// On failure it prints {"error": "..."} and exits 1. Everything goes through
// the Akonadi client library, so changes are seen by KMail/KOrganizer and
// synchronised by the resources exactly as if made in the GUI.

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

#include <Akonadi/AddressAttribute>
#include <Akonadi/AgentInstance>
#include <Akonadi/AgentManager>
#include <Akonadi/Collection>
#include <Akonadi/CollectionFetchJob>
#include <Akonadi/CollectionFetchScope>
#include <Akonadi/CollectionStatistics>
#include <Akonadi/Item>
#include <Akonadi/ItemCreateJob>
#include <Akonadi/ItemDeleteJob>
#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>
#include <Akonadi/ItemModifyJob>
#include <Akonadi/ItemMoveJob>
#include <Akonadi/MessageParts>
#include <Akonadi/MessageQueueJob>
#include <Akonadi/SentBehaviourAttribute>
#include <Akonadi/TransportAttribute>

#include <PIM/emailquery.h>
#include <PIM/resultiterator.h>

#include <KMime/Message>

using namespace Akonadi;

namespace
{
[[noreturn]] void fail(const QString &msg)
{
    QJsonObject o{{QStringLiteral("error"), msg}};
    QTextStream(stdout) << QJsonDocument(o).toJson(QJsonDocument::Compact) << '\n';
    exit(1);
}

void emitJson(const QJsonValue &v)
{
    QJsonDocument doc = v.isArray() ? QJsonDocument(v.toArray()) : QJsonDocument(v.toObject());
    QFile out;
    out.open(stdout, QIODevice::WriteOnly);
    out.write(doc.toJson(QJsonDocument::Compact));
    out.write("\n");
}

void run(KJob *job)
{
    if (!job->exec()) {
        fail(job->errorString());
    }
}

QString mailTypeName()
{
    return QStringLiteral("message/rfc822");
}

QJsonArray strList(const QStringList &l)
{
    return QJsonArray::fromStringList(l);
}

QStringList toStrList(const QJsonValue &v)
{
    QStringList l;
    for (const auto &x : v.toArray()) {
        l << x.toString();
    }
    return l;
}

Item::List toItems(const QJsonValue &v)
{
    Item::List l;
    for (const auto &x : v.toArray()) {
        l << Item(x.toInteger());
    }
    if (l.isEmpty()) {
        fail(QStringLiteral("no item ids given"));
    }
    return l;
}

QJsonObject itemJson(const Item &it, bool withPayload)
{
    QJsonObject o;
    o[QStringLiteral("id")] = it.id();
    o[QStringLiteral("collection")] = it.parentCollection().isValid() ? it.parentCollection().id() : it.storageCollectionId();
    o[QStringLiteral("mimetype")] = it.mimeType();
    o[QStringLiteral("remote_id")] = it.remoteId();
    o[QStringLiteral("size")] = it.size();
    o[QStringLiteral("modified")] = it.modificationTime().toString(Qt::ISODate);
    QJsonArray flags;
    const auto fl = it.flags();
    for (const auto &f : fl) {
        flags << QString::fromUtf8(f);
    }
    o[QStringLiteral("flags")] = flags;

    if (it.mimeType() == mailTypeName() && it.hasPayload<KMime::Message::Ptr>()) {
        const auto m = it.payload<KMime::Message::Ptr>();
        if (auto h = m->subject(false)) {
            o[QStringLiteral("subject")] = h->asUnicodeString();
        }
        if (auto h = m->from(false)) {
            o[QStringLiteral("from")] = h->asUnicodeString();
        }
        if (auto h = m->to(false)) {
            o[QStringLiteral("to")] = h->asUnicodeString();
        }
        if (auto h = m->cc(false)) {
            o[QStringLiteral("cc")] = h->asUnicodeString();
        }
        if (auto h = m->date(false)) {
            o[QStringLiteral("date")] = h->dateTime().toString(Qt::ISODate);
        }
        if (auto h = m->messageID(false)) {
            o[QStringLiteral("message_id")] = QString::fromUtf8(h->identifier());
        }
    }
    if (withPayload && it.hasPayload()) {
        o[QStringLiteral("payload_b64")] = QString::fromLatin1(it.payloadData().toBase64());
    }
    return o;
}

// payload: "none" | "envelope" | "full"
void scope(ItemFetchJob *job, const QString &payload)
{
    auto &s = job->fetchScope();
    s.setAncestorRetrieval(ItemFetchScope::Parent);
    s.setFetchModificationTime(true);
    if (payload == QLatin1String("full")) {
        s.fetchFullPayload(true);
    } else if (payload == QLatin1String("envelope")) {
        s.fetchPayloadPart(MessagePart::Envelope);
    }
}

QJsonArray itemsJson(const Item::List &items, bool withPayload)
{
    QJsonArray arr;
    for (const auto &it : items) {
        arr << itemJson(it, withPayload);
    }
    return arr;
}

// ---- commands ---------------------------------------------------------

QJsonValue cmdCollections(const QJsonObject &)
{
    auto job = new CollectionFetchJob(Collection::root(), CollectionFetchJob::Recursive);
    job->fetchScope().setIncludeStatistics(true);
    run(job);
    QJsonArray arr;
    const auto cols = job->collections();
    for (const auto &c : cols) {
        QJsonObject o;
        o[QStringLiteral("id")] = c.id();
        o[QStringLiteral("parent")] = c.parentCollection().id();
        o[QStringLiteral("name")] = c.displayName();
        o[QStringLiteral("resource")] = c.resource();
        o[QStringLiteral("mimetypes")] = strList(c.contentMimeTypes());
        o[QStringLiteral("virtual")] = c.isVirtual();
        o[QStringLiteral("count")] = c.statistics().count();
        o[QStringLiteral("unread")] = c.statistics().unreadCount();
        const auto r = c.rights();
        o[QStringLiteral("can_create")] = bool(r & Collection::CanCreateItem);
        o[QStringLiteral("can_change")] = bool(r & Collection::CanChangeItem);
        o[QStringLiteral("can_delete")] = bool(r & Collection::CanDeleteItem);
        if (auto a = c.attribute("SpecialCollectionAttribute")) {
            o[QStringLiteral("special")] = QString::fromUtf8(a->serialized());
        }
        arr << o;
    }
    return arr;
}

// {collection, limit, offset, payload}
QJsonValue cmdItems(const QJsonObject &a)
{
    auto job = new ItemFetchJob(Collection(a[QStringLiteral("collection")].toInteger()));
    scope(job, a[QStringLiteral("payload")].toString(QStringLiteral("envelope")));
    const int limit = a[QStringLiteral("limit")].toInt(-1);
    if (limit > 0) {
        job->setLimit(limit, a[QStringLiteral("offset")].toInt(0), Qt::DescendingOrder);
    }
    run(job);
    return itemsJson(job->items(), a[QStringLiteral("payload")].toString() == QLatin1String("full"));
}

// {ids, payload}
QJsonValue cmdGet(const QJsonObject &a)
{
    auto job = new ItemFetchJob(toItems(a[QStringLiteral("ids")]));
    const QString payload = a[QStringLiteral("payload")].toString(QStringLiteral("full"));
    scope(job, payload);
    run(job);
    return itemsJson(job->items(), payload == QLatin1String("full"));
}

// {text, subject, body, from, to, involves, collections, read, important,
//  attachment, limit}
QJsonValue cmdSearchMail(const QJsonObject &a)
{
    Search::PIM::EmailQuery q;
    auto s = [&](const char *k) {
        return a[QLatin1String(k)].toString();
    };
    if (!s("text").isEmpty()) {
        q.matches(s("text"));
    }
    if (!s("subject").isEmpty()) {
        q.subjectMatches(s("subject"));
    }
    if (!s("body").isEmpty()) {
        q.bodyMatches(s("body"));
    }
    if (!s("from").isEmpty()) {
        q.setFrom(s("from"));
    }
    if (a.contains(QStringLiteral("to"))) {
        q.setTo(toStrList(a[QStringLiteral("to")]));
    }
    if (a.contains(QStringLiteral("involves"))) {
        q.setInvolves(toStrList(a[QStringLiteral("involves")]));
    }
    if (a.contains(QStringLiteral("collections"))) {
        QList<Collection::Id> ids;
        for (const auto &x : a[QStringLiteral("collections")].toArray()) {
            ids << x.toInteger();
        }
        q.setCollection(ids);
    }
    if (a.contains(QStringLiteral("read"))) {
        q.setRead(a[QStringLiteral("read")].toBool());
    }
    if (a.contains(QStringLiteral("important"))) {
        q.setImportant(a[QStringLiteral("important")].toBool());
    }
    if (a.contains(QStringLiteral("attachment"))) {
        q.setAttachment(a[QStringLiteral("attachment")].toBool());
    }
    q.setSplitSearchMatchString(true);
    const int limit = a[QStringLiteral("limit")].toInt(50);
    q.setLimit(limit);

    Item::List hits;
    auto it = q.exec();
    while (it.next() && hits.size() < limit) {
        hits << Item(it.id());
    }
    if (hits.isEmpty()) {
        return QJsonArray();
    }
    // The index can lag behind deletions, so tolerate ids that are gone.
    auto job = new ItemFetchJob(hits);
    scope(job, QStringLiteral("envelope"));
    job->fetchScope().setIgnoreRetrievalErrors(true);
    job->exec();
    // keep the index's ordering (newest first)
    QHash<Item::Id, Item> byId;
    const auto items = job->items();
    for (const auto &i : items) {
        byId.insert(i.id(), i);
    }
    QJsonArray arr;
    for (const auto &h : std::as_const(hits)) {
        if (byId.contains(h.id())) {
            arr << itemJson(byId.value(h.id()), false);
        }
    }
    return arr;
}

// {ids, add, remove}
QJsonValue cmdFlags(const QJsonObject &a)
{
    auto fetch = new ItemFetchJob(toItems(a[QStringLiteral("ids")]));
    run(fetch);
    Item::List items = fetch->items();
    for (auto &it : items) {
        for (const auto &f : toStrList(a[QStringLiteral("add")])) {
            it.setFlag(f.toUtf8());
        }
        for (const auto &f : toStrList(a[QStringLiteral("remove")])) {
            it.clearFlag(f.toUtf8());
        }
    }
    auto job = new ItemModifyJob(items);
    job->disableRevisionCheck();
    run(job);
    return QJsonObject{{QStringLiteral("changed"), int(items.size())}};
}

// {ids, collection}
QJsonValue cmdMove(const QJsonObject &a)
{
    const auto items = toItems(a[QStringLiteral("ids")]);
    run(new ItemMoveJob(items, Collection(a[QStringLiteral("collection")].toInteger())));
    return QJsonObject{{QStringLiteral("moved"), int(items.size())}};
}

// {ids}
QJsonValue cmdDelete(const QJsonObject &a)
{
    const auto items = toItems(a[QStringLiteral("ids")]);
    run(new ItemDeleteJob(items));
    return QJsonObject{{QStringLiteral("deleted"), int(items.size())}};
}

// {collection, mimetype, payload_b64, flags}
QJsonValue cmdCreate(const QJsonObject &a)
{
    Item it(a[QStringLiteral("mimetype")].toString());
    it.setPayloadFromData(QByteArray::fromBase64(a[QStringLiteral("payload_b64")].toString().toLatin1()));
    if (!it.hasPayload()) {
        fail(QStringLiteral("payload could not be parsed for mimetype ") + it.mimeType());
    }
    for (const auto &f : toStrList(a[QStringLiteral("flags")])) {
        it.setFlag(f.toUtf8());
    }
    auto job = new ItemCreateJob(it, Collection(a[QStringLiteral("collection")].toInteger()));
    run(job);
    return QJsonObject{{QStringLiteral("id"), job->item().id()}};
}

// {id, payload_b64}
QJsonValue cmdUpdate(const QJsonObject &a)
{
    auto fetch = new ItemFetchJob(Item(a[QStringLiteral("id")].toInteger()));
    run(fetch);
    if (fetch->items().isEmpty()) {
        fail(QStringLiteral("item not found"));
    }
    Item it = fetch->items().constFirst();
    it.setPayloadFromData(QByteArray::fromBase64(a[QStringLiteral("payload_b64")].toString().toLatin1()));
    if (!it.hasPayload()) {
        fail(QStringLiteral("payload could not be parsed for mimetype ") + it.mimeType());
    }
    run(new ItemModifyJob(it));
    return QJsonObject{{QStringLiteral("id"), it.id()}};
}

// {raw_b64, transport, from, to, cc, bcc, sent_collection}
QJsonValue cmdSend(const QJsonObject &a)
{
    KMime::Message::Ptr msg(new KMime::Message);
    msg->setContent(QByteArray::fromBase64(a[QStringLiteral("raw_b64")].toString().toLatin1()));
    msg->parse();

    const QStringList to = toStrList(a[QStringLiteral("to")]);
    const QStringList cc = toStrList(a[QStringLiteral("cc")]);
    const QStringList bcc = toStrList(a[QStringLiteral("bcc")]);
    if (to.isEmpty() && cc.isEmpty() && bcc.isEmpty()) {
        fail(QStringLiteral("no recipients"));
    }
    const int transport = a[QStringLiteral("transport")].toInt(-1);
    if (transport < 0) {
        fail(QStringLiteral("no transport id"));
    }

    auto job = new MessageQueueJob;
    job->setMessage(msg);
    job->transportAttribute().setTransportId(transport);
    job->addressAttribute().setFrom(a[QStringLiteral("from")].toString());
    job->addressAttribute().setTo(to);
    job->addressAttribute().setCc(cc);
    job->addressAttribute().setBcc(bcc);
    const qint64 sent = a[QStringLiteral("sent_collection")].toInteger(-1);
    if (sent > 0) {
        job->sentBehaviourAttribute().setSentBehaviour(SentBehaviourAttribute::MoveToCollection);
        job->sentBehaviourAttribute().setMoveToCollection(Collection(sent));
    }
    run(job);
    return QJsonObject{{QStringLiteral("queued"), true}};
}

// {resource} or {collection}
QJsonValue cmdSync(const QJsonObject &a)
{
    if (a.contains(QStringLiteral("collection"))) {
        AgentManager::self()->synchronizeCollection(Collection(a[QStringLiteral("collection")].toInteger()));
        return QJsonObject{{QStringLiteral("requested"), true}};
    }
    auto inst = AgentManager::self()->instance(a[QStringLiteral("resource")].toString());
    if (!inst.isValid()) {
        fail(QStringLiteral("unknown resource"));
    }
    inst.synchronize();
    return QJsonObject{{QStringLiteral("requested"), true}};
}

QJsonValue cmdResources(const QJsonObject &)
{
    QJsonArray arr;
    const auto insts = AgentManager::self()->instances();
    for (const auto &i : insts) {
        arr << QJsonObject{{QStringLiteral("id"), i.identifier()},
                           {QStringLiteral("name"), i.name()},
                           {QStringLiteral("type"), i.type().identifier()},
                           {QStringLiteral("online"), i.isOnline()},
                           {QStringLiteral("status"), i.statusMessage()}};
    }
    return arr;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("akpim"));
    if (argc < 2) {
        fail(QStringLiteral("usage: akpim <command>  (JSON request on stdin)"));
    }
    const QString cmd = QString::fromLocal8Bit(argv[1]);

    QFile in;
    in.open(stdin, QIODevice::ReadOnly);
    const QByteArray raw = in.readAll().trimmed();
    QJsonObject args;
    if (!raw.isEmpty()) {
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(raw, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            fail(QStringLiteral("bad request JSON: ") + err.errorString());
        }
        args = doc.object();
    }

    using Fn = QJsonValue (*)(const QJsonObject &);
    static const QHash<QString, Fn> commands{
        {QStringLiteral("collections"), cmdCollections},
        {QStringLiteral("resources"), cmdResources},
        {QStringLiteral("items"), cmdItems},
        {QStringLiteral("get"), cmdGet},
        {QStringLiteral("search_mail"), cmdSearchMail},
        {QStringLiteral("flags"), cmdFlags},
        {QStringLiteral("move"), cmdMove},
        {QStringLiteral("delete"), cmdDelete},
        {QStringLiteral("create"), cmdCreate},
        {QStringLiteral("update"), cmdUpdate},
        {QStringLiteral("send"), cmdSend},
        {QStringLiteral("sync"), cmdSync},
    };
    const auto fn = commands.value(cmd);
    if (!fn) {
        fail(QStringLiteral("unknown command: ") + cmd);
    }
    emitJson(fn(args));
    return 0;
}
