using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class PaymentChannel: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid FlexConnectId { get; set; }
        
    [MaxLength(100)]
    public string Name { get; set; }
    [MaxLength(350)]
    public string LogoUrl { get; set; }
    public bool IsDefault { get; set; }
    public bool IsActive { get; set; }
    public decimal ProcessingFee { get; set; } = 0.001m; // a default processing fee of 0.001% for every transaction
    [MaxLength(250)]
    public string Description { get; set; }
    
    [Column(TypeName = "jsonb")] public List<string> SupportedCountries { get; set; }
    
    //configurations
    // allow users to set up specific configurations for the payment channel: both online and in-store
    [Column(TypeName = "jsonb")] 
    public PaymentChannelConfig Configurations { get; set; }
    
    public Guid WebhookRegistryId { get; set; }
    
    public int TenantId { get; set; }
}