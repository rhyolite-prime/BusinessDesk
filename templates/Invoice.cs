using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;

namespace RhyolitePos.Models;

public class Invoice : Abp.Domain.Entities.Auditing.FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid CustomerId { get; set; }
    [MaxLength(130)]
    public string CustomerName { get; set; }
    [MaxLength(15)]
    public string CustomerMobileNumber { get; set; }
    [MaxLength(60)]
    public string CustomerEmail { get; set; }
    
    [MaxLength(20)]
    public string InvoiceNumber { get; set; }
    
    public Guid LinkedWssdCodeId { get; set; }
    
    [MaxLength(50)]
    public string WssdShortName { get; set; }
    public DateTime? ProjectedPayDate { get; set; }
    public DateTime ExpiryDate { get; set; }
    [MaxLength(350)]
    public string Notes { get; set; }
    public bool SendEmail { get; set; }
    public bool SendSms { get; set; }
    [System.ComponentModel.DataAnnotations.Schema.Column(TypeName = "jsonb")] public List<QuotationOrInvoiceItem> Details { get; set; }
    public decimal SubTotal { get; set; }
    public decimal DiscountAmount { get; set; }
    public decimal Total { get; set; }
    public decimal AmountPaid { get; set; }
    
    public int SettlementType { get; set; } // SettlementType enum
    
    public int TenantId { get; set; }
}