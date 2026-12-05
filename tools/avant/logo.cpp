// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "logo.hpp"

namespace avant::cli {
namespace {

constexpr std::string_view kStandard = R"AVANT(                         /\
                       //  \\
                      //    \\
                     //      \\
                    //        \\
                   //          \\
                  //            \\
                 //              \\
                //                \\
               //                  \\
                ______________________________________>
                -------------------------------------->
            //                        \\
           //                          \\
          //                            \\
         //                              \\
        //                                \\)AVANT";

constexpr std::string_view kCompact = R"AVANT(            /\
          //  \\
         //    \\
        //      \\
         _________________>
         ----------------->
     //            \\
    //              \\
   //                \\)AVANT";

}  // namespace

Logo logo(LogoVariant variant) {
  if (variant == LogoVariant::compact) {
    return {kCompact, 27, 9};
  }
  return {kStandard, 55, 17};
}

Logo logo_for_columns(unsigned columns) {
  return logo(columns >= 56 ? LogoVariant::standard : LogoVariant::compact);
}

}  // namespace avant::cli
