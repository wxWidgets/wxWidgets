/*
 *  Name:        wx/warnsuppress.h
 *  Purpose:     Global compiler warning suppressions for building wx
 *  Author:
 *  Created:     2026-12-01
 *  Licence:     wxWindows licence
 */

 /* This file is for suppressing warnings that occur while compiling the
  * wxWidgets library itself. These suppressions should not be used
  * in headers, to avoid altering any custom warning settings the
  * library user might have in effect. */

 /* THIS IS A C FILE, DON'T USE C++ FEATURES (IN PARTICULAR COMMENTS) IN IT */

#ifndef WX_WARNSUPPRESS_INCLUDED
#define WX_WARNSUPPRESS_INCLUDED

#include "wx/compiler.h"

/* all of these were originally in wx/defs.h */
#ifdef __VISUALC__
    /*  the only "real" warning here is 4244 but there are just too many of them */
    /*  in our code... one day someone should go and fix them but until then... */
    #pragma warning(disable:4244)    /*  conversion from double to float */

    /*
        TODO: this warning should really be enabled as it can be genuinely
              useful, check where does it occur in wxWidgets
     */
    #pragma warning(disable: 4127) /*  conditional expression is constant */

    /*
       When compiling with VC++ 7 /Wp64 option we get thousands of warnings for
       conversion from size_t to int or long. Some precious few of them might
       be worth looking into but unfortunately it seems infeasible to fix all
       the other, harmless ones (e.g. inserting static_cast<int>(s.length())
       everywhere this method is used though we are quite sure that using >4GB
       strings is a bad idea anyhow) so just disable it globally for now.
     */
    /* conversion from 'size_t' to 'unsigned long', possible loss of data */
    #pragma warning(disable:4267)

    /*
       VC++ 8 gives a warning when using standard functions such as sprintf,
       localtime, ... -- stop this madness, unless the user had already done it
     */
    #ifndef _CRT_SECURE_NO_DEPRECATE
        #define _CRT_SECURE_NO_DEPRECATE 1
    #endif
    #ifndef _CRT_NON_CONFORMING_SWPRINTFS
        #define _CRT_NON_CONFORMING_SWPRINTFS 1
    #endif
    #ifndef _SCL_SECURE_NO_WARNINGS
        #define _SCL_SECURE_NO_WARNINGS 1
    #endif
    #ifndef _CRT_SECURE_NO_WARNINGS
        #define _CRT_SECURE_NO_WARNINGS
    #endif

#endif /* __VISUALC__ */

#endif /* WX_WARNSUPPRESS_INCLUDED */
