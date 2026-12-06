using System;
using System.ComponentModel.DataAnnotations;

namespace RhyolitePos.Models;

public class CreditTerm: Abp.Domain.Entities.Auditing.FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    [Required]
    [MaxLength(50)]
    public string Code { get; set; }
    
    [Required]
    [MaxLength(100)]
    public string Name { get; set; }
    
    [MaxLength(500)]
    public string Description { get; set; }
    
    // Term configuration
    [Required]
    [Range(1, 365)]
    public int TermDays { get; set; }
    
    [Range(0, 100)]
    public decimal DefaultInterestRate { get; set; }
    
    [Range(0, 100)]
    public decimal DefaultPenaltyRate { get; set; }
    
    [Range(0, 365)]
    public int GracePeriodDays { get; set; }

    [Range(0, 100)]
    public int DefaultNumberOfInstallments { get; set; }
    
    // Type and status
    public bool IsActive { get; set; } = true;
    public bool IsDefault { get; set; }
    
    // Amount restrictions
    [Range(0, double.MaxValue)]
    public decimal MinAmount { get; set; }
    
    [Range(0, double.MaxValue)]
    public decimal MaxAmount { get; set; }
    
    // Eligibility
    [Range(0, 1000)]
    public int MinCreditScore { get; set; }
    
    public int TenantId { get; set; }
}