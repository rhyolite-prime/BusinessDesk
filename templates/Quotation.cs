using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;

namespace RhyolitePos.Models;

public class Quotation : Abp.Domain.Entities.Auditing.FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid CustomerId { get; set; }
    [MaxLength(130)]
    public string CustomerName { get; set; }
    
    [MaxLength(15)]
    public string CustomerMobileNumber { get; set; }
    [MaxLength(100)]
    public string CustomerEmail { get; set; }
    [MaxLength(30)]
    public string QuotationNumber { get; set; }
    [MaxLength(350)]
    public string Notes { get; set; }
    public bool IsConvertedToInvoice { get; set; }
    [System.ComponentModel.DataAnnotations.Schema.Column(TypeName = "jsonb")] public List<QuotationOrInvoiceItem> Details { get; set; }
    public decimal SubTotal { get; set; }
    public decimal DiscountAmount { get; set; }
    public decimal Total { get; set; }
    public int TenantId { get; set; }
}