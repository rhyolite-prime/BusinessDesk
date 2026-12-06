using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class OrderItem 
    {
        public Guid ItemId { get; set; }
        [MaxLength(100)]
        public string ItemName { get; set; }
        [MaxLength(50)]
        public string Sku { get; set; }
        [MaxLength(40)]
        public string ItemQr { get; set; }
        public int Quantity { get; set; }
        [MaxLength(40)]
        public decimal UnitPrice { get; set; }
        public decimal UnitCostPrice { get; set; }
        public decimal DiscountAmount { get; set; }
        public decimal ItemWeight { get; set; }
        [MaxLength(100)]
        public string Image { get; set; }
        [MaxLength(20)]
        public string ReceiptNo { get; set; }
        public bool HasDelivery { get; set; }
        public int TenantId { get; set; }
    }
    
    public class ShipmentItem 
    {
        public Guid ItemId { get; set; }
        [MaxLength(100)]
        public string ItemName { get; set; }
        [MaxLength(50)]
        public string Sku { get; set; }
        [MaxLength(40)]
        public string ItemQr { get; set; }
        public int Quantity { get; set; }
        [MaxLength(40)]
        public decimal UnitPrice { get; set; }
        public decimal ItemWeight { get; set; }
        [MaxLength(100)]
        public string Image { get; set; }
        
    }
}
