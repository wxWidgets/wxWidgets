/////////////////////////////////////////////////////////////////////////////
// Name:        src/osx/cocoa/power.mm
// Purpose:     wxPowerResource implementation for OSX
// Author:      Tobias Taschner
// Created:     2014-08-09
// Copyright:   (c) wxWidgets team
// Licence:     wxWindows licence
/////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------------------
// headers
// ----------------------------------------------------------------------------

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
  #include "wx/module.h"
  #include "wx/window.h"
#endif

#include "wx/power.h"
#include "wx/atomic.h"
#include "wx/osx/private.h"
#include "wx/osx/private/available.h"

#include <IOKit/pwr_mgt/IOPMLib.h>

#import <Cocoa/Cocoa.h>

static wxAtomicInt g_powerResourceScreenRefCount = 0;
static wxAtomicInt g_powerResourceSystemRefCount = 0;

// ----------------------------------------------------------------------------
// wxCocoaPowerModule
// ----------------------------------------------------------------------------

@interface wxCocoaPowerEventsObserver : NSObject
@end

@implementation wxCocoaPowerEventsObserver

- (id)init {
    self = [super init];
    if (self) {
        NSNotificationCenter *center = [[NSWorkspace sharedWorkspace] notificationCenter];

        // Register for "will sleep" notification
        [center addObserver:self
                   selector:@selector(handleWillSleep:)
                       name:NSWorkspaceWillSleepNotification
                     object:nil];

        // Register for "did wake" notification
        [center addObserver:self
                   selector:@selector(handleDidWake:)
                       name:NSWorkspaceDidWakeNotification
                     object:nil];
    }
    return self;
}

- (void)dealloc {
    [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver:self];
    [super dealloc];
}

- (void)handleWillSleep:(NSNotification *)notification {
    wxPowerEvent event(wxEVT_POWER_SUSPENDED);

    for ( auto tlw : wxTopLevelWindows )
        tlw->HandleWindowEvent(event);
}

- (void)handleDidWake:(NSNotification *)notification {
    wxPowerEvent event(wxEVT_POWER_RESUME);

    for ( auto tlw : wxTopLevelWindows )
        tlw->HandleWindowEvent(event);
}

@end

namespace {
// the global power events observer
static wxCFRef<wxCocoaPowerEventsObserver*> g_powerEventsObserver;

// add power observers on init and remove on exit
class wxCocoaPowerModule : public wxModule
{
public:
    bool OnInit() override { return true; }
    void OnExit() override
    {
        // There should be no other threads by now, so no locking is needed.
        if ( g_powerResourceSystemRefCount )
        {
            g_powerEventsObserver.reset();

            g_powerResourceSystemRefCount = 0;
        }
    }

private:
    wxDECLARE_NO_COPY_CLASS(wxCocoaPowerModule);
};
}; // anonymous namespace

// ----------------------------------------------------------------------------
// wxPowerResource
// ----------------------------------------------------------------------------

// The activities preventing the display and the system from sleeping.
static NSObject* g_screenActivity = nil;
static NSObject* g_systemActivity = nil;

static wxAtomicInt& GetPowerResourceRefCount(wxPowerResourceKind kind)
{
    return kind == wxPOWER_RESOURCE_SCREEN ? g_powerResourceScreenRefCount
                                           : g_powerResourceSystemRefCount;
}

bool UpdatePowerResourceUsage(wxPowerResourceKind kind, const wxString& reason)
{
    const wxAtomicInt& refCount = GetPowerResourceRefCount(kind);
    NSObject*& activity = kind == wxPOWER_RESOURCE_SCREEN ? g_screenActivity
                                                          : g_systemActivity;

    if ( refCount >= 1 )
    {
        wxCFStringRef cfreason(reason);
        if( reason.IsEmpty())
            cfreason = wxString("User Activity");

        if ( !activity )
        {
            NSActivityOptions
                options = NSActivityUserInitiated |
                          NSActivityIdleSystemSleepDisabled;

            if ( kind == wxPOWER_RESOURCE_SCREEN )
                options |= NSActivityIdleDisplaySleepDisabled;

            activity = [[NSProcessInfo processInfo]
                        beginActivityWithOptions:options
                        reason:cfreason.AsNSString()];
            [activity retain];
            return true;
        }
    }
    else if ( refCount == 0 )
    {
        if ( activity )
        {
            [[NSProcessInfo processInfo]
             endActivity:(id)activity];
            [activity release];
            activity = nil;
        }

        if ( kind == wxPOWER_RESOURCE_SYSTEM )
            g_powerEventsObserver.reset();
    }

    return true;
}

bool
wxPowerResource::Acquire(wxPowerResourceKind kind,
                         const wxString& reason,
                         wxPowerBlockKind blockKind)
{
    wxAtomicInt& refCount = GetPowerResourceRefCount(kind);

    if ( blockKind == wxPOWER_DELAY )
    {
        wxAtomicInc(refCount);

        if ( kind == wxPOWER_RESOURCE_SYSTEM )
        {
            if ( g_powerEventsObserver.get() == nullptr )
            {
                g_powerEventsObserver = [[wxCocoaPowerEventsObserver alloc] init];
            }
        }

        return true;
    }

    wxAtomicInc(refCount);

    bool success = UpdatePowerResourceUsage(kind, reason);
    if (!success)
        wxAtomicDec(refCount);

    return success;
}

void wxPowerResource::Release(wxPowerResourceKind kind)
{
    wxAtomicInt& refCount = GetPowerResourceRefCount(kind);

    if ( refCount > 0 )
    {
        wxAtomicDec(refCount);
    }
    else
    {
        wxFAIL_MSG("Power resource was not acquired");
    }

    UpdatePowerResourceUsage(kind, "");
}
