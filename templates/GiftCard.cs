using System;
using Abp.Domain.Entities;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class GiftCard: FullAuditedEntity<Guid>, IMustHaveTenant
{
    public string Code { get; set; }
    public decimal Balance { get; set; }
    public DateTime ExpiryDate { get; set; }
    public bool IsActive { get; set; }
    public DateTime? RedeemedAt { get; set; }
    public int TenantId { get; set; }
}