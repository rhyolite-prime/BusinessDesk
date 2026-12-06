using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class ShopCart: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
      
    public Guid ItemId { get; set; }
    [MaxLength(350)]
    public string ItemImageUrl { get; set; }
    [MaxLength(100)]
    public string ItemName { get; set; }
    [MaxLength(30)]
    public string Sku { get; set; }
    [MaxLength(40)]
    public string ItemQr { get; set; }
    public decimal UnitPrice { get; set; }
    public int Quantity { get; set; }
    public int MinOrderQuantity { get; set; }
    //
    [MaxLength(65)]
    public string Username { get; set; }
    
    public Guid CustomerId { get; set; }
    public int TenantId { get; set; }
}