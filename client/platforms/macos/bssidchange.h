#pragma once

#import <Foundation/Foundation.h>

namespace BssidChange
{
    inline NSArray *primaryKeys()
    {
        return @[ @"State:/Network/Global/IPv4", @"State:/Network/Global/IPv6" ];
    }

    inline NSDictionary *primaryNetwork(NSDictionary *snapshot)
    {
        return [snapshot dictionaryWithValuesForKeys:primaryKeys()];
    }

    inline bool shouldReconnect(NSDictionary *snapshot, NSDictionary *previous, NSString *wifi)
    {
        if (!wifi.length || ![previous isEqual:primaryNetwork(snapshot)]) {
            return true;
        }

        NSDictionary *ipv4 = snapshot[@"State:/Network/Global/IPv4"];
        NSDictionary *ipv6 = snapshot[@"State:/Network/Global/IPv6"];
        NSDictionary *primary = ipv4 ?: ipv6;
        NSString *name = primary[@"PrimaryInterface"];
        NSString *service = primary[@"PrimaryService"];
        if (!name.length || !service.length || [wifi isEqual:name]
            || (ipv6 && (![name isEqual:ipv6[@"PrimaryInterface"]] || ![service isEqual:ipv6[@"PrimaryService"]]))) {
            return true;
        }

        NSString *key = [NSString stringWithFormat:@"Setup:/Network/Service/%@/Interface", service];
        NSDictionary *interface = snapshot[key];
        return ![interface[@"Hardware"] isEqual:@"Ethernet"] || ![name isEqual:interface[@"DeviceName"]];
    }
}
