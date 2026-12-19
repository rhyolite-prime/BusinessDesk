using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class CreditSale: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid MerchantId { get; set; }
    
    [MaxLength(100)]
    public string MerchantName { get; set; }
    public decimal PrincipalAmount { get; set; }
    public decimal OutstandingAmount { get; set; }
    public Guid CreditTermId { get; set; }
    public int CreditTermDays { get; set; }
    public DateTime CreditStartDate { get; set; }
    public DateTime DueDate { get; set; }
    public decimal InterestRate { get; set; }
    public decimal PenaltyRate { get; set; }
    public int NumberOfInstallments { get; set; }
    public int Status { get; set; } // credit sale status enum
    [MaxLength(100)]
    public string CommentsOrNotes { get; set; }
    [MaxLength(100)]
    public string ClientReferenceId { get; set; }
    public int TenantId { get; set; }
    
}