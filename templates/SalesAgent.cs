using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class SalesAgent: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    [MaxLength(50)]
    public string Name { get; set; }
    public Guid BranchId { get; set; }
    [MaxLength(50)]
    public string BranchName { get; set; }
    [MaxLength(150)]
    public string LogoUrl { get; set; }
    [MaxLength(150)]
    public string Description { get; set; }
    public bool IsActive { get; set; }
    [MaxLength(15)]
    public Guid MerchantId { get; set; }
    [MaxLength(100)]
    public string MerchantName { get; set; }
    [MaxLength(50)]
    public string Status { get; set; } // awaiting deployment, learning mode, busy, experimental, limited functionality, unspecialized,
    public int TenantId { get; set; }
    
}