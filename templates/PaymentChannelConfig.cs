using System.Collections.Generic;

namespace RhyolitePos.Models;

public class PaymentChannelConfig
{
    public decimal MinimumAmount { get; set; }
    public decimal MaximumAmount { get; set; }
    //behavioral configurations
    public Dictionary<string, string> ResponseFieldMapping { get; set; } // Fields to extract from the 3rd-party API response
    
    public int RedirectTimeoutSeconds { get; set; }
    
    public string FlowType { get; set; } //redirect, embedded content, text display, QR display.
    
    //specify field that will be used facilitate the FlowType
    
    public string DynamicContentTemplate { get; set; } // For dynamic content (e.g., QR code, instructions) [message]
    
    //provide extra configurations for managing webhooks or callbacks
}