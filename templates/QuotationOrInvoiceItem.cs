using System;
using System.ComponentModel.DataAnnotations;

namespace RhyolitePos.Models;

public class SaleItem
{
    public Guid Id { get; set; }
    public Guid ItemId { get; set; }
    public string ItemName { get; set; }
    public string Sku { get; set; }
    public string ItemQr { get; set; }
    public int Quantity { get; set; }
    public decimal UnitPrice { get; set; }
    public decimal SubTotal { get; set; }
}

public class QuotationOrInvoiceItem
{
    public Guid Id { get; set; }
    public Guid ItemId { get; set; }
    public string ItemName { get; set; }
    public string Sku { get; set; }
    public string ItemQr { get; set; }
    public int Quantity { get; set; }
    public decimal UnitPrice { get; set; }
    public bool DiscountAsPercentage { get; set; }
    public decimal Discount { get; set; }
    public decimal SubTotal { get; set; }
    public decimal DiscountAmount { get; set; }
}
