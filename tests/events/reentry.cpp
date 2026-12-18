///////////////////////////////////////////////////////////////////////////////
// Name:        tests/events/reentry.cpp
// Purpose:     Test event handlers that are not to be re-entered (wxReEntry)
// Created:     2026-12-18
///////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "testprec.h"

#include "wx/event.h"

#include <functional>
#include <vector>

// A handler is re-entered when an event for it is processed while it is still
// running, e.g. by a nested event loop (a modal dialog, an assert dialog...)
// run from inside it. Here that nested loop is played by processing events
// directly from inside the handler, so that nothing depends on timing.

// ----------------------------------------------------------------------------
// test event and handlers
// ----------------------------------------------------------------------------

namespace
{

class ReEntryEvent;
wxDEFINE_EVENT(ReEntryEventType, ReEntryEvent);

// It keeps its id when cloned: a requeued event is a clone of the one that
// arrived.
class ReEntryEvent : public wxEvent
{
public:
    explicit ReEntryEvent(int id) : wxEvent(id, ReEntryEventType) { }

    virtual wxEvent *Clone() const override { return new ReEntryEvent(*this); }
};

class ReEntryHandler : public wxEvtHandler
{
public:
    void OnEvent(ReEntryEvent& event) { Handle(event.GetId()); }
    void OnAnyEvent(wxEvent& event) { Handle(event.GetId()); }

    // The event with id 0 sends two more, with ids 1 and 2, from inside its
    // handler, as a nested event loop would deliver them.
    void Handle(int id)
    {
        m_ids.push_back(id);
        if ( ++m_depth > m_maxDepth )
            m_maxDepth = m_depth;

        if ( id == 0 )
        {
            for ( int n = 1; n <= 2; ++n )
            {
                ReEntryEvent e(n);
                ProcessEvent(e);
            }
        }

        --m_depth;
    }

    // wxEvtHandler has no public way to ask this
    bool HasPending() const
    {
        return m_pendingEvents && !m_pendingEvents->IsEmpty();
    }

    void ProcessAllPending()
    {
        while ( HasPending() )
            ProcessPendingEvents();
    }

    std::vector<int> m_ids;  // the events handled, in the order handled
    int m_depth = 0;
    int m_maxDepth = 0;
};

ReEntryHandler* gs_reEntryHandler = nullptr;

void GlobalOnReEntryEvent(ReEntryEvent& event)
{
    gs_reEntryHandler->Handle(event.GetId());
}

// Sends the event with id 0 and checks what became of the two sent meanwhile
void CheckReEntered(ReEntryHandler& handler)
{
    ReEntryEvent e(0);
    handler.ProcessEvent(e);

    CHECK( handler.m_ids == (std::vector<int>{0, 1, 2}) );
    CHECK( handler.m_maxDepth == 2 );
}

void CheckDropped(ReEntryHandler& handler)
{
    ReEntryEvent e(0);
    CHECK( handler.ProcessEvent(e) );

    CHECK( handler.m_ids == std::vector<int>{0} );
    CHECK( handler.m_maxDepth == 1 );
    CHECK( !handler.HasPending() );

    // Once it has returned, the handler is called as usual
    ReEntryEvent e3(3);
    handler.ProcessEvent(e3);
    CHECK( handler.m_ids == (std::vector<int>{0, 3}) );
}

void CheckRequeued(ReEntryHandler& handler)
{
    ReEntryEvent e(0);
    CHECK( handler.ProcessEvent(e) );

    CHECK( handler.m_ids == std::vector<int>{0} );
    REQUIRE( handler.HasPending() );

    handler.ProcessAllPending();
    CHECK( handler.m_ids == (std::vector<int>{0, 1, 2}) );
    CHECK( handler.m_maxDepth == 1 );
}

} // anonymous namespace

TEST_CASE("Event::ReEntryAllowed", "[event][reentry]")
{
    ReEntryHandler handler;

    SECTION("Bind() as before")
    {
        handler.Bind(ReEntryEventType, &ReEntryHandler::OnEvent, &handler);
        CheckReEntered(handler);
    }

    SECTION("Bind() with wxReEntry::Allow")
    {
        handler.Bind(wxReEntry::Allow, ReEntryEventType, &ReEntryHandler::OnEvent, &handler);
        CheckReEntered(handler);
    }

    SECTION("Connect() as before")
    {
        handler.Connect(ReEntryEventType, wxEventHandler(ReEntryHandler::OnAnyEvent));
        CheckReEntered(handler);
    }
}

TEST_CASE("Event::ReEntryDropped", "[event][reentry]")
{
    ReEntryHandler handler;

    SECTION("Bind() method")
    {
        handler.Bind(wxReEntry::Drop, ReEntryEventType, &ReEntryHandler::OnEvent, &handler);
        CheckDropped(handler);
    }

    SECTION("Bind() method with an id range")
    {
        handler.Bind(wxReEntry::Drop, ReEntryEventType, &ReEntryHandler::OnEvent, &handler, 0, 9);
        CheckDropped(handler);
    }

    SECTION("Bind() function")
    {
        gs_reEntryHandler = &handler;
        handler.Bind(wxReEntry::Drop, ReEntryEventType, GlobalOnReEntryEvent);
        CheckDropped(handler);
        gs_reEntryHandler = nullptr;
    }

    SECTION("Bind() functor")
    {
        handler.Bind(wxReEntry::Drop, ReEntryEventType,
                     [&handler](ReEntryEvent& event) { handler.Handle(event.GetId()); });
        CheckDropped(handler);
    }

    SECTION("Connect()")
    {
        handler.Connect(wxReEntry::Drop, ReEntryEventType,
                        wxEventHandler(ReEntryHandler::OnAnyEvent));
        CheckDropped(handler);
    }

    SECTION("Connect() with an id")
    {
        handler.Connect(wxReEntry::Drop, wxID_ANY, ReEntryEventType,
                        wxEventHandler(ReEntryHandler::OnAnyEvent));
        CheckDropped(handler);
    }

    SECTION("Connect() with an id range")
    {
        handler.Connect(wxReEntry::Drop, 0, 9, ReEntryEventType,
                        wxEventHandler(ReEntryHandler::OnAnyEvent));
        CheckDropped(handler);
    }
}

TEST_CASE("Event::ReEntryRequeued", "[event][reentry]")
{
    ReEntryHandler handler;

    SECTION("Bind() method")
    {
        handler.Bind(wxReEntry::Requeue, ReEntryEventType, &ReEntryHandler::OnEvent, &handler);
        CheckRequeued(handler);
    }

    SECTION("Bind() functor")
    {
        handler.Bind(wxReEntry::Requeue, ReEntryEventType,
                     [&handler](ReEntryEvent& event) { handler.Handle(event.GetId()); });
        CheckRequeued(handler);
    }

    SECTION("Connect()")
    {
        handler.Connect(wxReEntry::Requeue, ReEntryEventType,
                        wxEventHandler(ReEntryHandler::OnAnyEvent));
        CheckRequeued(handler);
    }
}

TEST_CASE("Event::SetReEntry", "[event][reentry]")
{
    ReEntryHandler handler;

    SECTION("Connect()ed handler")
    {
        handler.Connect(ReEntryEventType, wxEventHandler(ReEntryHandler::OnAnyEvent));
        CHECK( handler.SetReEntry(wxReEntry::Drop, ReEntryEventType,
                                  wxEventHandler(ReEntryHandler::OnAnyEvent)) );
        CheckDropped(handler);
    }

    SECTION("Connect()ed handler with an id")
    {
        handler.Connect(wxID_ANY, ReEntryEventType, wxEventHandler(ReEntryHandler::OnAnyEvent));
        CHECK( handler.SetReEntry(wxReEntry::Requeue, wxID_ANY, ReEntryEventType,
                                  wxEventHandler(ReEntryHandler::OnAnyEvent)) );
        CheckRequeued(handler);
    }

    SECTION("Bind()ed method")
    {
        handler.Bind(ReEntryEventType, &ReEntryHandler::OnEvent, &handler);
        CHECK( handler.SetReEntry(wxReEntry::Requeue, ReEntryEventType,
                                  &ReEntryHandler::OnEvent, &handler) );
        CheckRequeued(handler);
    }

    SECTION("Back to wxReEntry::Allow")
    {
        handler.Bind(wxReEntry::Drop, ReEntryEventType, &ReEntryHandler::OnEvent, &handler);
        CHECK( handler.SetReEntry(wxReEntry::Allow, ReEntryEventType,
                                  &ReEntryHandler::OnEvent, &handler) );
        CheckReEntered(handler);
    }

    SECTION("Handler that isn't bound")
    {
        CHECK( !handler.SetReEntry(wxReEntry::Drop, ReEntryEventType,
                                   &ReEntryHandler::OnEvent, &handler) );

        handler.Bind(ReEntryEventType, &ReEntryHandler::OnEvent, &handler);
        CHECK( !handler.SetReEntry(wxReEntry::Drop, ReEntryEventType,
                                   wxEventHandler(ReEntryHandler::OnAnyEvent)) );
        CheckReEntered(handler);
    }
}

TEST_CASE("Event::ReEntryOtherHandlers", "[event][reentry]")
{
    // While a handler that isn't to be re-entered runs, only its own events
    // are held back: the other handlers still get theirs.
    ReEntryHandler handler;
    handler.Bind(wxReEntry::Drop, ReEntryEventType, &ReEntryHandler::OnEvent, &handler, 0, 2);

    int otherCalls = 0;
    handler.Bind(ReEntryEventType, [&otherCalls](ReEntryEvent&) { ++otherCalls; }, 5);

    int idleCalls = 0;
    handler.Bind(wxReEntry::Drop, wxEVT_IDLE,
                 [&handler, &idleCalls](wxIdleEvent&)
                 {
                     ++idleCalls;

                     ReEntryEvent e0(0);
                     handler.ProcessEvent(e0);

                     ReEntryEvent e5(5);
                     handler.ProcessEvent(e5);

                     wxIdleEvent again;
                     handler.ProcessEvent(again);
                 });

    wxIdleEvent idle;
    handler.ProcessEvent(idle);

    CHECK( idleCalls == 1 );
    CHECK( handler.m_ids == std::vector<int>{0} );
    CHECK( otherCalls == 1 );
}

TEST_CASE("Event::ReEntryUnbindFromHandler", "[event][reentry]")
{
    // A handler may unbind itself while events for it are held back
    ReEntryHandler handler;
    int calls = 0;

    struct Unbinder
    {
        ReEntryHandler& handler;
        int& calls;

        void OnEvent(ReEntryEvent& event)
        {
            ++calls;
            if ( event.GetId() != 0 )
                return;

            ReEntryEvent e1(1);
            handler.ProcessEvent(e1);

            CHECK( handler.Unbind(ReEntryEventType, &Unbinder::OnEvent, this) );
        }
    } unbinder = { handler, calls };

    handler.Bind(wxReEntry::Requeue, ReEntryEventType, &Unbinder::OnEvent, &unbinder);

    ReEntryEvent e0(0);
    handler.ProcessEvent(e0);

    // The held back event is queued again, but no longer finds the handler
    handler.ProcessAllPending();
    CHECK( calls == 1 );
}

#if wxUSE_EXCEPTIONS

TEST_CASE("Event::ReEntryThrowingHandler", "[event][reentry]")
{
    // When a handler throws, it is no longer counted as running, and what was
    // held back meanwhile is queued again
    ReEntryHandler handler;
    handler.Bind(wxReEntry::Requeue, ReEntryEventType,
                 [&handler](ReEntryEvent& event)
                 {
                     handler.Handle(event.GetId());
                     if ( event.GetId() == 0 )
                         throw 17;
                 });

    ReEntryEvent e0(0);
    CHECK_THROWS_AS( handler.ProcessEvent(e0), int );

    handler.ProcessAllPending();
    CHECK( handler.m_ids == (std::vector<int>{0, 1, 2}) );

    ReEntryEvent e3(3);
    handler.ProcessEvent(e3);
    CHECK( handler.m_ids == (std::vector<int>{0, 1, 2, 3}) );
}

#endif // wxUSE_EXCEPTIONS

namespace
{

class CallAfterReEntryHandler : public wxEvtHandler
{
public:
    explicit CallAfterReEntryHandler(wxReEntry reEntry) : m_reEntry(reEntry) { }

    // The call with 0 asks for two more, and for a different method, then
    // runs what is pending from inside itself, as a nested event loop would.
    void Run(int n)
    {
        m_ran.push_back(n);
        if ( m_running )
            m_ranInside.push_back(n);

        if ( n != 0 )
            return;

        m_running = true;
        CallAfter(m_reEntry, &CallAfterReEntryHandler::Run, 1);
        CallAfter(m_reEntry, &CallAfterReEntryHandler::Run, 2);
        CallAfter(m_reEntry, &CallAfterReEntryHandler::Other);
        ProcessAllPending();
        m_running = false;
    }

    void Other() { m_otherRanInside = m_running; }

    // wxEvtHandler has no public way to ask this
    bool HasPending() const
    {
        return m_pendingEvents && !m_pendingEvents->IsEmpty();
    }

    void ProcessAllPending()
    {
        while ( HasPending() )
            ProcessPendingEvents();
    }

    const wxReEntry m_reEntry;
    std::vector<int> m_ran;
    std::vector<int> m_ranInside;
    bool m_running = false;
    bool m_otherRanInside = false;
};

} // anonymous namespace

TEST_CASE("Event::CallAfterReEntry", "[event][reentry][callafter]")
{
    SECTION("wxReEntry::Allow")
    {
        CallAfterReEntryHandler handler(wxReEntry::Allow);
        handler.CallAfter(wxReEntry::Allow, &CallAfterReEntryHandler::Run, 0);
        handler.ProcessAllPending();

        CHECK( handler.m_ran == (std::vector<int>{0, 1, 2}) );
        CHECK( handler.m_ranInside == (std::vector<int>{1, 2}) );
        CHECK( handler.m_otherRanInside );
    }

    SECTION("wxReEntry::Drop")
    {
        CallAfterReEntryHandler handler(wxReEntry::Drop);
        handler.CallAfter(wxReEntry::Drop, &CallAfterReEntryHandler::Run, 0);
        handler.ProcessAllPending();

        CHECK( handler.m_ran == std::vector<int>{0} );
        CHECK( handler.m_otherRanInside );  // only the same method is dropped
    }

    SECTION("wxReEntry::Requeue")
    {
        CallAfterReEntryHandler handler(wxReEntry::Requeue);
        handler.CallAfter(wxReEntry::Requeue, &CallAfterReEntryHandler::Run, 0);
        handler.ProcessAllPending();

        CHECK( handler.m_ran == (std::vector<int>{0, 1, 2}) );
        CHECK( handler.m_ranInside.empty() );
        CHECK( handler.m_otherRanInside );
    }

    SECTION("Functor")
    {
        CallAfterReEntryHandler handler(wxReEntry::Drop);
        int calls = 0;
        std::function<void()> f;
        f = [&handler, &calls, &f]()
            {
                if ( ++calls == 1 )
                {
                    handler.CallAfter(wxReEntry::Drop, f);
                    handler.ProcessAllPending();
                }
            };

        handler.CallAfter(wxReEntry::Drop, f);
        handler.ProcessAllPending();
        CHECK( calls == 1 );
    }
}

// ----------------------------------------------------------------------------
// groups
// ----------------------------------------------------------------------------

TEST_CASE("Event::ReEntryValue", "[event][reentry][group]")
{
    CHECK( sizeof(wxReEntry) == sizeof(void*) );

    // The constants, in bits 0 and 1: 00 allow, 01 drop, 10 requeue
    constexpr wxReEntry allow(wxReEntry::Allow);
    constexpr wxReEntry drop(wxReEntry::Drop);
    constexpr wxReEntry requeue(wxReEntry::Requeue);
    CHECK( wxReEntry().GetPolicy().GetBits() == 0 );
    CHECK( allow.GetPolicy().GetBits() == 0 );
    CHECK( drop.GetPolicy().GetBits() == 1 );
    CHECK( requeue.GetPolicy().GetBits() == 2 );
    CHECK( !allow.IsPrevented() );
    CHECK( drop.IsPrevented() );
    CHECK( !drop.IsRequeued() );
    CHECK( requeue.IsRequeued() );
    CHECK( allow.GetGroup() == 0 );
    CHECK( drop.GetGroup() == 0 );
    CHECK( requeue.GetGroup() == 0 );

    // A group: 5 bits a character, first character lowest, a..z are 1..26
    // and '_' is 27
    constexpr wxReEntry ab = wxReEntry::Requeue("ab");
    CHECK( ab.GetPolicy().GetBits() == 2 );
    CHECK( ab.GetGroup() == (1u | 2u << 5) );

    constexpr wxReEntry longest = wxReEntry::Drop("zz___z");
    CHECK( longest.GetPolicy().GetBits() == 1 );
    CHECK( longest.GetGroup() == (26u | 26u << 5 | 27u << 10 | 27u << 15 |
                                  27u << 20 | 26u << 25) );

    // The same group whatever the policy, a different one for another name
    constexpr wxReEntry audioDrop = wxReEntry::Drop("audio");
    constexpr wxReEntry audioRequeue = wxReEntry::Requeue("audio");
    constexpr wxReEntry video = wxReEntry::Requeue("video");
    CHECK( audioDrop.GetGroup() != 0 );
    CHECK( audioDrop.GetGroup() == audioRequeue.GetGroup() );
    CHECK( video.GetGroup() != audioRequeue.GetGroup() );

    // The group's default (11), which is Requeue until set otherwise
    constexpr wxReEntry audio("audio");
    CHECK( audio.GetGroup() == audioDrop.GetGroup() );
    CHECK( audio.IsPrevented() );
    CHECK( audio.GetPolicy() == wxReEntryPolicy(2) );
}

namespace
{

// Its handlers log the ids of the events they get, in one log that can be
// shared with other handlers. The first handler called, of all those sharing
// the log, then runs m_inside, playing the nested event loop.
class GroupHandler : public wxEvtHandler
{
public:
    explicit GroupHandler(std::vector<int>& log) : m_log(log) { }

    void Add(wxReEntry reEntry, int id)
    {
        Bind(reEntry, ReEntryEventType,
             [this](ReEntryEvent& event) { Got(event.GetId()); }, id);
    }

    void Got(int id)
    {
        m_log.push_back(id);
        if ( m_log.size() == 1 && m_inside )
            m_inside();
    }

    void Send(int id)
    {
        ReEntryEvent e(id);
        ProcessEvent(e);
    }

    bool HasPending() const
    {
        return m_pendingEvents && !m_pendingEvents->IsEmpty();
    }

    void ProcessAllPending()
    {
        while ( HasPending() )
            ProcessPendingEvents();
    }

    std::function<void()> m_inside;

private:
    std::vector<int>& m_log;
};

} // anonymous namespace

TEST_CASE("Event::ReEntryGroup", "[event][reentry][group]")
{
    std::vector<int> log;
    GroupHandler handler(log);
    handler.Add(wxReEntry::Requeue("audio"), 1);
    handler.Add(wxReEntry::Requeue("audio"), 2);
    handler.Add(wxReEntry::Drop("audio"), 3);
    handler.Add(wxReEntry::Requeue("video"), 4);              // another group
    handler.Add(wxReEntry::Allow, 5);   // no group

    handler.m_inside = [&handler]()
    {
        handler.Send(2);
        handler.Send(3);
        handler.Send(1);
        handler.Send(4);
        handler.Send(5);
    };

    handler.Send(1);

    // While 1 runs, nothing else of its group does, but the others do
    CHECK( log == (std::vector<int>{1, 4, 5}) );

    // Then what its group held back, in the order it came; 3 was dropped
    handler.ProcessAllPending();
    CHECK( log == (std::vector<int>{1, 4, 5, 2, 1}) );
}

TEST_CASE("Event::ReEntryGroupAcrossHandlers", "[event][reentry][group]")
{
    // A group can have handlers on any number of wxEvtHandler objects
    std::vector<int> log;
    GroupHandler first(log);
    GroupHandler second(log);
    first.Add(wxReEntry::Requeue("audio"), 1);
    second.Add(wxReEntry::Requeue("audio"), 2);

    first.m_inside = [&second]() { second.Send(2); };
    first.Send(1);

    CHECK( log == std::vector<int>{1} );
    CHECK( !first.HasPending() );
    REQUIRE( second.HasPending() );   // queued again to the handler it was sent to

    second.ProcessAllPending();
    CHECK( log == (std::vector<int>{1, 2}) );
}

TEST_CASE("Event::ReEntryGroupCallAfter", "[event][reentry][group][callafter]")
{
    // Handlers and CallAfter() calls share their groups
    std::vector<int> log;
    GroupHandler handler(log);
    handler.Add(wxReEntry::Requeue("audio"), 1);

    SECTION("CallAfter() while a handler of its group runs")
    {
        handler.m_inside = [&handler, &log]()
        {
            handler.CallAfter(wxReEntry::Requeue("audio"), [&log]() { log.push_back(10); });
            handler.CallAfter(wxReEntry::Drop("audio"), [&log]() { log.push_back(20); });
            handler.CallAfter([&log]() { log.push_back(30); });
            handler.ProcessAllPending();
        };

        handler.Send(1);
        CHECK( log == (std::vector<int>{1, 30}) );

        handler.ProcessAllPending();
        CHECK( log == (std::vector<int>{1, 30, 10}) );
    }

    SECTION("An event while a CallAfter() call of its group runs")
    {
        bool sentInside = false;
        handler.CallAfter(wxReEntry::Requeue("audio"), [&handler, &log, &sentInside]()
            {
                log.push_back(10);
                handler.Send(1);
                sentInside = true;
            });

        handler.ProcessAllPending();
        CHECK( sentInside );
        CHECK( log == (std::vector<int>{10, 1}) );   // 1 came after the call
    }
}

#if wxUSE_EXCEPTIONS

TEST_CASE("Event::ReEntryGroupThrowingHandler", "[event][reentry][group]")
{
    // When a handler of a group throws, the group is no longer running, and
    // what was held back meanwhile is queued again
    std::vector<int> log;
    GroupHandler handler(log);
    handler.Add(wxReEntry::Requeue("audio"), 2);
    handler.Bind(wxReEntry::Requeue("audio"), ReEntryEventType,
                 [&handler, &log](ReEntryEvent&)
                 {
                     log.push_back(1);
                     handler.Send(2);
                     throw 17;
                 }, 1);

    CHECK_THROWS_AS( handler.Send(1), int );
    CHECK( log == std::vector<int>{1} );

    handler.ProcessAllPending();
    CHECK( log == (std::vector<int>{1, 2}) );

    CHECK_THROWS_AS( handler.Send(1), int );   // the group isn't held
    CHECK( log == (std::vector<int>{1, 2, 1}) );
}

#endif // wxUSE_EXCEPTIONS

TEST_CASE("Event::ReEntryGroupDefault", "[event][reentry][group]")
{
    // Requeue until set otherwise
    CHECK( wxReEntry("dflt").IsRequeued() );
    CHECK( wxReEntry::GetGroupDefault("dflt") == wxReEntryPolicy(2) );

    std::vector<int> log;
    GroupHandler handler(log);
    handler.Add("dflt", 1);
    handler.Add("dflt", 2);
    handler.Add(wxReEntry::Requeue("dflt"), 3);   // its own policy, whatever the default
    handler.m_inside = [&handler]()
    {
        handler.Send(2);
        handler.Send(3);
    };

    SECTION("Requeue by default")
    {
        handler.Send(1);
        handler.ProcessAllPending();
        CHECK( log == (std::vector<int>{1, 2, 3}) );
    }

    SECTION("Drop, set before the event")
    {
        wxReEntry::SetGroupDefault("dflt", wxReEntry::Drop);
        CHECK( !wxReEntry("dflt").IsRequeued() );

        handler.Send(1);
        handler.ProcessAllPending();
        CHECK( log == (std::vector<int>{1, 3}) );
    }

    SECTION("Looked up when each event arrives")
    {
        handler.m_inside = [&handler]()
        {
            handler.Send(2);                                   // requeued
            wxReEntry::SetGroupDefault("dflt", wxReEntry::Drop);
            handler.Send(2);                                   // dropped
        };

        handler.Send(1);
        handler.ProcessAllPending();
        CHECK( log == (std::vector<int>{1, 2}) );
    }

    // Back to the default, for the other tests
    wxReEntry::SetGroupDefault("dflt", wxReEntry::Requeue);
    CHECK( wxReEntry("dflt").IsRequeued() );
}

TEST_CASE("Event::ReEntryGroupEnabled", "[event][reentry][group]")
{
    // Enabled until disabled
    CHECK( wxReEntry::IsGroupEnabled("onoff") );

    std::vector<int> log;
    GroupHandler handler(log);
    handler.Add(wxReEntry::Requeue("onoff"), 1);
    handler.Add(wxReEntry::Drop("onoff"), 2);
    handler.m_inside = [&handler]()
    {
        handler.Send(2);
        handler.Send(1);
    };

    SECTION("Enabled")
    {
        handler.Send(1);
        CHECK( log == std::vector<int>{1} );

        handler.ProcessAllPending();
        CHECK( log == (std::vector<int>{1, 1}) );
    }

    SECTION("Disabled: re-entered as with wxReEntry::Allow")
    {
        wxReEntry::SetGroupEnabled("onoff", false);
        CHECK( !wxReEntry::IsGroupEnabled("onoff") );
        CHECK( !wxReEntry::IsGroupEnabled(wxReEntry::Drop("onoff")) );  // only the name matters

        handler.Send(1);
        CHECK( log == (std::vector<int>{1, 2, 1}) );
        CHECK( !handler.HasPending() );
    }

    SECTION("Looked up when each event arrives")
    {
        handler.m_inside = [&handler]()
        {
            handler.Send(1);                                     // held back
            wxReEntry::SetGroupEnabled("onoff", false);
            handler.Send(2);                                     // re-entered
        };

        handler.Send(1);
        CHECK( log == (std::vector<int>{1, 2}) );

        // What was held back before is still queued again
        handler.ProcessAllPending();
        CHECK( log == (std::vector<int>{1, 2, 1}) );
    }

    // Back to enabled, for the other tests
    wxReEntry::SetGroupEnabled("onoff", true);
    CHECK( wxReEntry::IsGroupEnabled("onoff") );
}
