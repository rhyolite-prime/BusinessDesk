using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class CreditAdjustment: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid CreditSaleId { get; set; }
    public decimal AdjustmentDate { get; set; }
    public decimal Amount { get; set; }
    [MaxLength(100)]
    public string Reason { get; set; }
    public int AdjustmentType { get; set; }
    
    public int TenantId { get; set; }
}