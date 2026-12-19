using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class Currency: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    [MaxLength(100)]
    public string Name { get; set; }
    [MaxLength(100)]
    public string CurrencyCode { get; set; }
    [MaxLength(150)]
    public string MinorName { get; set; }
    public decimal BuyRate { get; set; }
    public decimal SellRate { get; set; }
    public bool IsDefault { get; set; }
    [Column(TypeName = "jsonb")] public List<CurrencyRate> Rates { get; set; }
    public int TenantId { get; set; }
}